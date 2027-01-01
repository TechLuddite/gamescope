#include <catch2/catch_test_macros.hpp>

#include "rendervulkan.hpp"

#include <cstdint>
#include <vector>

namespace {

struct FreeCommandBuffersCall {
	VkDevice device;
	VkCommandPool pool;
	VkCommandBuffer cmdBuffer;
};

std::vector<FreeCommandBuffersCall> g_freeCalls;

VKAPI_ATTR void VKAPI_CALL FakeFreeCommandBuffers(
	VkDevice device,
	VkCommandPool commandPool,
	uint32_t commandBufferCount,
	const VkCommandBuffer *pCommandBuffers)
{
	for (uint32_t i = 0; i < commandBufferCount; ++i)
		g_freeCalls.push_back({ device, commandPool, pCommandBuffers[i] });
}

class TestVulkanDevice : public CVulkanDevice
{
public:
	TestVulkanDevice(VkDevice dev, VkCommandPool primaryPool, VkCommandPool generalPool)
	{
		m_device = dev;
		m_commandPool = primaryPool;
		m_generalCommandPool = generalPool;
		vk.FreeCommandBuffers = FakeFreeCommandBuffers;
	}
};

template <typename Handle>
Handle FakeHandle(uintptr_t value)
{
	return reinterpret_cast<Handle>(value);
}

} // namespace

TEST_CASE("CVulkanCmdBuffer frees to its allocating command pool", "[vulkan_cmdbuf]")
{
	g_freeCalls.clear();

	const VkDevice fakeDevice = FakeHandle<VkDevice>(0x1000);
	const VkCommandPool primaryPool = FakeHandle<VkCommandPool>(0x2000);
	const VkCommandPool generalPool = FakeHandle<VkCommandPool>(0x3000);
	const VkQueue primaryQueue = FakeHandle<VkQueue>(0x4000);
	const VkQueue generalQueue = FakeHandle<VkQueue>(0x5000);
	const VkCommandBuffer primaryCmdBuf = FakeHandle<VkCommandBuffer>(0x6000);
	const VkCommandBuffer reshadeCmdBuf = FakeHandle<VkCommandBuffer>(0x7000);

	TestVulkanDevice device(fakeDevice, primaryPool, generalPool);

	SECTION("command buffer from commandPool frees back to commandPool")
	{
		{
			CVulkanCmdBuffer cmd(&device, primaryCmdBuf, device.commandPool(), primaryQueue, 2);
			REQUIRE(cmd.commandPool() == primaryPool);
		}

		REQUIRE(g_freeCalls.size() == 1);
		REQUIRE(g_freeCalls[0].device == fakeDevice);
		REQUIRE(g_freeCalls[0].pool == primaryPool);
		REQUIRE(g_freeCalls[0].cmdBuffer == primaryCmdBuf);
	}

	SECTION("command buffer from generalCommandPool frees back to generalCommandPool")
	{
		{
			CVulkanCmdBuffer cmd(&device, reshadeCmdBuf, device.generalCommandPool(), generalQueue, 0);
			REQUIRE(cmd.commandPool() == generalPool);
		}

		REQUIRE(g_freeCalls.size() == 1);
		REQUIRE(g_freeCalls[0].device == fakeDevice);
		REQUIRE(g_freeCalls[0].pool == generalPool);
		REQUIRE(g_freeCalls[0].pool != primaryPool);
		REQUIRE(g_freeCalls[0].cmdBuffer == reshadeCmdBuf);
	}
}
