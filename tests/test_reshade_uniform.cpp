#include <catch2/catch_test_macros.hpp>

#include "backend.h"
#include "rendervulkan.hpp"
#include "reshade_effect_manager.hpp"

#include "effect_codegen.hpp"
#include "effect_parser.hpp"
#include "effect_preprocessor.hpp"

#include <drm_fourcc.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <memory>
#include <string>
#include <unistd.h>
#include <sys/stat.h>
#include <vector>

namespace {

constexpr uint32_t kWidth = 32;
constexpr uint32_t kHeight = 32;

const char kZeroUniformFx[] =
	"void PostProcessVS(in uint id : SV_VertexID, out float4 position : SV_Position, out float2 texcoord : TEXCOORD)\n"
	"{\n"
	"    texcoord.x = (id == 2) ? 2.0 : 0.0;\n"
	"    texcoord.y = (id == 1) ? 2.0 : 0.0;\n"
	"    position = float4(texcoord * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
	"}\n"
	"\n"
	"texture texColorBuffer : COLOR;\n"
	"sampler colorSamplerLinear { Texture = texColorBuffer; };\n"
	"\n"
	"void PS(in float4 pos : SV_Position, in float2 texcoord : TEXCOORD, out float4 fragColor : SV_Target)\n"
	"{\n"
	"    fragColor = float4(1, 0, 0, 0);\n"
	"}\n"
	"\n"
	"technique Test\n"
	"{\n"
	"    pass\n"
	"    {\n"
	"        VertexShader = PostProcessVS;\n"
	"        PixelShader = PS;\n"
	"    }\n"
	"}\n";

const char kWithUniformFx[] =
	"void PostProcessVS(in uint id : SV_VertexID, out float4 position : SV_Position, out float2 texcoord : TEXCOORD)\n"
	"{\n"
	"    texcoord.x = (id == 2) ? 2.0 : 0.0;\n"
	"    texcoord.y = (id == 1) ? 2.0 : 0.0;\n"
	"    position = float4(texcoord * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
	"}\n"
	"\n"
	"uniform float4 UserColor = float4(0.0, 1.0, 0.0, 1.0);\n"
	"\n"
	"texture texColorBuffer : COLOR;\n"
	"sampler colorSamplerLinear { Texture = texColorBuffer; };\n"
	"\n"
	"void PS(in float4 pos : SV_Position, in float2 texcoord : TEXCOORD, out float4 fragColor : SV_Target)\n"
	"{\n"
	"    fragColor = UserColor;\n"
	"}\n"
	"\n"
	"technique Test\n"
	"{\n"
	"    pass\n"
	"    {\n"
	"        VertexShader = PostProcessVS;\n"
	"        PixelShader = PS;\n"
	"    }\n"
	"}\n";

std::string g_home;

void mkdir_p(const std::string &path)
{
	std::string cur;
	for (char c : path)
	{
		cur.push_back(c);
		if (c == '/')
			mkdir(cur.c_str(), 0755);
	}
	mkdir(path.c_str(), 0755);
}

void write_file(const std::string &path, const char *contents)
{
	std::ofstream out(path, std::ios::binary);
	REQUIRE(out.good());
	out << contents;
	REQUIRE(out.good());
}

void prepare_shader_home()
{
	char tmpl[] = "/tmp/gamescope-reshade-XXXXXX";
	char *dir = mkdtemp(tmpl);
	REQUIRE(dir != nullptr);
	g_home = dir;
	setenv("HOME", g_home.c_str(), 1);

	const std::string shaderDir = g_home + "/.local/share/gamescope/reshade/Shaders";
	mkdir_p(shaderDir);
	write_file(shaderDir + "/zero_uniform.fx", kZeroUniformFx);
	write_file(shaderDir + "/with_uniform.fx", kWithUniformFx);
}

reshadefx::module compile_fx(const std::string &path)
{
	reshadefx::preprocessor pp;
	pp.add_macro_definition("__RESHADE__", "2147483647");
	pp.add_macro_definition("__RESHADE_PERFORMANCE_MODE__", "0");
	pp.add_macro_definition("__VENDOR__", "0");
	pp.add_macro_definition("__DEVICE__", "0");
	pp.add_macro_definition("__RENDERER__", "131072");
	pp.add_macro_definition("__APPLICATION__", "0");
	pp.add_macro_definition("BUFFER_WIDTH", "32");
	pp.add_macro_definition("BUFFER_HEIGHT", "32");
	pp.add_macro_definition("BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)");
	pp.add_macro_definition("BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)");
	pp.add_macro_definition("BUFFER_COLOR_SPACE", "0");
	pp.add_macro_definition("BUFFER_COLOR_BIT_DEPTH", "8");
	pp.add_macro_definition("GAMESCOPE", "1");
	pp.add_macro_definition("GAMESCOPE_SDR_ON_HDR_NITS", "0");
	REQUIRE(pp.append_file(path));
	REQUIRE(pp.errors().empty());

	std::unique_ptr<reshadefx::codegen> codegen(reshadefx::create_codegen_spirv(
		true, true, false, false));
	reshadefx::parser parser;
	REQUIRE(parser.parse(pp.output(), codegen.get()));
	REQUIRE(parser.errors().empty());

	reshadefx::module module;
	codegen->write_result(module);
	return module;
}

// OpDecorate decoration literal DescriptorSet == 34.
bool spirv_declares_descriptor_set(const std::vector<char> &code, uint32_t set)
{
	if (code.size() < 20 || (code.size() % 4) != 0)
		return false;

	const auto *words = reinterpret_cast<const uint32_t *>(code.data());
	const size_t count = code.size() / 4;
	size_t i = 5;
	while (i < count)
	{
		const uint32_t wordCount = words[i] >> 16;
		const uint32_t op = words[i] & 0xFFFFu;
		if (wordCount == 0 || i + wordCount > count)
			break;
		if (op == 71 && wordCount >= 4 && words[i + 2] == 34 && words[i + 3] == set)
			return true;
		i += wordCount;
	}
	return false;
}

class CaptureFd
{
public:
	explicit CaptureFd(const std::string &path)
		: m_path(path)
	{
		fflush(stdout);
		fflush(stderr);
		m_savedOut = dup(STDOUT_FILENO);
		m_savedErr = dup(STDERR_FILENO);
		m_file = fopen(m_path.c_str(), "w+");
		REQUIRE(m_file != nullptr);
		dup2(fileno(m_file), STDOUT_FILENO);
		dup2(fileno(m_file), STDERR_FILENO);
	}

	~CaptureFd()
	{
		restore();
	}

	std::string stop()
	{
		fflush(stdout);
		fflush(stderr);
		restore();
		std::ifstream in(m_path);
		return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	}

private:
	void restore()
	{
		if (m_savedOut < 0)
			return;
		fflush(stdout);
		fflush(stderr);
		dup2(m_savedOut, STDOUT_FILENO);
		dup2(m_savedErr, STDERR_FILENO);
		close(m_savedOut);
		close(m_savedErr);
		m_savedOut = -1;
		m_savedErr = -1;
		if (m_file)
		{
			fclose(m_file);
			m_file = nullptr;
		}
	}

	std::string m_path;
	int m_savedOut = -1;
	int m_savedErr = -1;
	FILE *m_file = nullptr;
};

class TestBackend final : public gamescope::CBaseBackend
{
public:
	bool Init() override { return true; }
	bool PostInit() override { return true; }
	std::span<const char *const> GetInstanceExtensions() const override { return {}; }
	std::span<const char *const> GetDeviceExtensions(VkPhysicalDevice) const override { return {}; }
	VkImageLayout GetPresentLayout() const override { return VK_IMAGE_LAYOUT_GENERAL; }
	void GetPreferredOutputFormat(uint32_t *pPrimary, uint32_t *pOverlay) const override
	{
		*pPrimary = DRM_FORMAT_ABGR8888;
		*pOverlay = DRM_FORMAT_ABGR8888;
	}
	bool ValidPhysicalDevice(VkPhysicalDevice) const override { return true; }
	void DirtyState(bool, bool) override {}
	bool PollState() override { return false; }
	std::shared_ptr<gamescope::BackendBlob> CreateBackendBlob(const std::type_info &, std::span<const uint8_t> data) override
	{
		return std::make_shared<gamescope::BackendBlob>(data);
	}
	gamescope::PrivateRc<gamescope::IBackendFb> ImportDmabufToBackend(wlr_dmabuf_attributes *) override { return nullptr; }
	bool UsesModifiers() const override { return false; }
	std::span<const uint64_t> GetSupportedModifiers(uint32_t) const override { return {}; }
	gamescope::IBackendConnector *GetCurrentConnector() override { return nullptr; }
	gamescope::IBackendConnector *GetConnector(gamescope::GamescopeScreenType) override { return nullptr; }
	bool SupportsPlaneHardwareCursor() const override { return false; }
	bool SupportsTearing() const override { return false; }
	bool UsesVulkanSwapchain() const override { return false; }
	bool IsSessionBased() const override { return false; }
	bool SupportsExplicitSync() const override { return false; }
	bool IsPaused() const override { return false; }
	bool IsVisible() const override { return true; }
	glm::uvec2 CursorSurfaceSize(glm::uvec2 size) const override { return size; }

protected:
	void OnBackendBlobDestroyed(gamescope::BackendBlob *) override {}
};

bool g_vulkanReady = false;

void init_vulkan_once()
{
	if (g_vulkanReady)
		return;

	setenv("VK_LOADER_LAYERS_ENABLE", "VK_LAYER_KHRONOS_validation", 1);
	setenv("VK_LOADER_LAYERS_DISABLE", "~implicit~", 1);
	setenv("GAMESCOPE_FORCE_GENERAL_QUEUE", "1", 1);
	setenv("MANGOHUD", "0", 1);

	REQUIRE(gamescope::IBackend::Set(new TestBackend()));
	VkInstance instance = vulkan_get_instance();
	REQUIRE(instance != VK_NULL_HANDLE);
	REQUIRE(vulkan_init(instance, VK_NULL_HANDLE));
	g_vulkanReady = true;
}

bool task_named(const char *name)
{
	DIR *dir = opendir("/proc/self/task");
	if (!dir)
		return false;

	bool found = false;
	while (dirent *ent = readdir(dir))
	{
		if (ent->d_name[0] == '.')
			continue;

		const std::string path = std::string("/proc/self/task/") + ent->d_name + "/comm";
		std::ifstream in(path);
		std::string comm;
		std::getline(in, comm);
		if (comm == name)
		{
			found = true;
			break;
		}
	}
	closedir(dir);
	return found;
}

// vulkan_init starts the composite compiler on "gamescope-shdr". That compiler
// emits a pre-existing YCbCr dynamic-index validation error. The reshade
// capture starts only after that thread has left /proc.
void wait_for_composite_compiler()
{
	const auto seen_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	bool seen = false;
	while (std::chrono::steady_clock::now() < seen_deadline)
	{
		if (task_named("gamescope-shdr"))
		{
			seen = true;
			break;
		}
		usleep(10000);
	}
	if (!seen)
		return;

	const auto done_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(150);
	while (task_named("gamescope-shdr"))
	{
		if (std::chrono::steady_clock::now() > done_deadline)
			FAIL("gamescope-shdr did not finish");
		usleep(50000);
	}
	usleep(100000);
}

ReshadeEffectKey make_key(const char *path)
{
	ReshadeEffectKey key{};
	key.path = path;
	key.bufferWidth = kWidth;
	key.bufferHeight = kHeight;
	key.bufferColorSpace = GAMESCOPE_APP_TEXTURE_COLORSPACE_SRGB;
	key.bufferFormat = VK_FORMAT_R8G8B8A8_UNORM;
	key.techniqueIdx = 0;
	return key;
}

void run_effect(const char *path)
{
	gamescope::Rc<CVulkanTexture> input(new CVulkanTexture());
	CVulkanTexture::createFlags flags;
	flags.bSampled = true;
	flags.bColorAttachment = true;
	REQUIRE(input->BInit(kWidth, kHeight, 1, DRM_FORMAT_ABGR8888, flags, nullptr));

	// A new image is UNDEFINED. The effect samples it as GENERAL, which is the
	// layout gamescope's compositor images are already in.
	{
		auto cmd = g_device.commandBuffer();
		REQUIRE(cmd);
		const VkImageMemoryBarrier barrier =
		{
			.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
			.srcAccessMask = 0,
			.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
			.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
			.newLayout = VK_IMAGE_LAYOUT_GENERAL,
			.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
			.image = input->vkImage(),
			.subresourceRange = {
				.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
				.levelCount = 1,
				.layerCount = 1,
			},
		};
		g_device.vk.CmdPipelineBarrier(cmd->rawBuffer(),
			VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &barrier);
		// submitInternal ends the buffer. Ending it here records the next
		// barrier outside of a begin.
		g_device.wait(g_device.submitInternal(cmd.get()));
	}

	ReshadeEffectPipeline *pipeline = g_reshadeManager.pipeline(make_key(path));
	REQUIRE(pipeline != nullptr);

	gamescope::Rc<CVulkanTexture> output;
	// Rc overloads operator& to return the stored pointer.
	const uint64_t seq = pipeline->execute(input, std::addressof(output));
	g_device.wait(seq);
	REQUIRE(output);
	REQUIRE(output->width() == kWidth);
	REQUIRE(output->height() == kHeight);
}

} // namespace

TEST_CASE("reshadefx omits descriptor set 0 when an effect has no uniforms", "[reshade_uniform]")
{
	prepare_shader_home();

	const reshadefx::module zero = compile_fx(g_home + "/.local/share/gamescope/reshade/Shaders/zero_uniform.fx");
	REQUIRE(zero.uniforms.empty());
	REQUIRE(zero.total_uniform_size == 0);
	REQUIRE_FALSE(spirv_declares_descriptor_set(zero.code, 0));
	REQUIRE(zero.samplers.size() == 1);

	const reshadefx::module with = compile_fx(g_home + "/.local/share/gamescope/reshade/Shaders/with_uniform.fx");
	REQUIRE(with.uniforms.size() == 1);
	REQUIRE(with.total_uniform_size > 0);
	REQUIRE(spirv_declares_descriptor_set(with.code, 0));
	REQUIRE(spirv_declares_descriptor_set(with.code, 1));
}

TEST_CASE("uniform-free and uniform ReShade effects initialize and render", "[reshade_uniform]")
{
	if (g_home.empty())
		prepare_shader_home();

	init_vulkan_once();
	wait_for_composite_compiler();

	CaptureFd capture(g_home + "/vulkan-log.txt");
	g_reshadeManager.init(&g_device);

	run_effect("zero_uniform.fx");
	run_effect("with_uniform.fx");
	g_reshadeManager.clear();

	// g_output outlives g_device. Releasing these after main returns calls
	// vkDestroyImageView on a validation layer that has already shut down.
	g_device.waitIdle();
	g_output.outputImages.clear();
	g_output.outputImagesPartialOverlay.clear();
	g_output.outputImages8bpc.clear();
	g_output.temporaryHackyBlankImage = nullptr;
	g_output.pScreenshotTextures[0] = nullptr;
	g_output.pScreenshotTextures[1] = nullptr;
	g_output.pCaptureTextures[0] = nullptr;
	g_output.pCaptureTextures[1] = nullptr;
	g_output.tmpOutput = nullptr;
	g_output.nisScalerImage = nullptr;
	g_output.nisUsmImage = nullptr;
	for (auto &luts : g_ColorMgmtLuts)
		luts.shutdown();

	const std::string log = capture.stop();
	INFO(log);
	REQUIRE(log.find("Validation Error") == std::string::npos);
	REQUIRE(log.find("VUID-VkBufferCreateInfo-size-00912") == std::string::npos);
	REQUIRE(log.find("vkCreateBuffer failed") == std::string::npos);
	REQUIRE(log.find("vkAllocateMemory failed") == std::string::npos);
}
