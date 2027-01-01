#pragma once

#include <cstdint>
#include <libdrm/drm_fourcc.h>
#include <vulkan/vulkan.h>

// Intel i915/xe KMS requires linear framebuffer strides to be at least 64-byte
// aligned (see intel_fb_stride_alignment() in drivers/gpu/drm/i915/display/intel_fb.c).
inline constexpr uint64_t kLinearScanoutPitchAlignment = 64;

inline constexpr uint64_t AlignLinearScanoutPitch( uint64_t ulRowPitch, uint64_t ulAlignment = kLinearScanoutPitchAlignment )
{
	if ( ulRowPitch == 0 || ulAlignment <= 1 )
		return ulRowPitch;

	if ( ( ulAlignment & ( ulAlignment - 1 ) ) != 0 )
		return ulRowPitch;

	const uint64_t ulMask = ulAlignment - 1;
	if ( ulRowPitch > UINT64_MAX - ulMask )
		return ulRowPitch;

	return ( ulRowPitch + ulMask ) & ~ulMask;
}

inline constexpr bool NeedsLinearScanoutPitchAlignment( uint64_t ulModifier, uint32_t uPlaneCount, uint64_t ulRowPitch, uint64_t *pAlignedPitch = nullptr )
{
	if ( ulModifier != DRM_FORMAT_MOD_LINEAR || uPlaneCount != 1 || ulRowPitch == 0 )
		return false;

	const uint64_t ulAligned = AlignLinearScanoutPitch( ulRowPitch );
	if ( ulAligned == ulRowPitch )
		return false;

	if ( pAlignedPitch != nullptr )
		*pAlignedPitch = ulAligned;

	return true;
}

inline constexpr VkSubresourceLayout BuildExplicitLinearModifierLayout( uint64_t ulOffset, uint64_t ulRowPitch )
{
	return VkSubresourceLayout{
		.offset = ulOffset,
		.size = 0,
		.rowPitch = ulRowPitch,
		.arrayPitch = 0,
		.depthPitch = 0,
	};
}

inline bool SwapModifierListForExplicit(
	VkImageCreateInfo &imageInfo,
	const VkImageDrmFormatModifierListCreateInfoEXT &modifierListInfo,
	VkImageDrmFormatModifierExplicitCreateInfoEXT &modifierExplicitInfo )
{
	if ( imageInfo.pNext == &modifierListInfo )
	{
		modifierExplicitInfo.pNext = modifierListInfo.pNext;
		imageInfo.pNext = &modifierExplicitInfo;
		return true;
	}

	auto *pCur = const_cast<VkBaseOutStructure *>( reinterpret_cast<const VkBaseOutStructure *>( imageInfo.pNext ) );
	while ( pCur != nullptr )
	{
		if ( pCur->pNext == reinterpret_cast<const VkBaseOutStructure *>( &modifierListInfo ) )
		{
			modifierExplicitInfo.pNext = modifierListInfo.pNext;
			pCur->pNext = reinterpret_cast<VkBaseOutStructure *>( &modifierExplicitInfo );
			return true;
		}
		pCur = pCur->pNext;
	}
	return false;
}
