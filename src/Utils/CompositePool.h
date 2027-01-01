#pragma once

#include <cstddef>
#include <optional>

namespace gamescope
{
	class CompositePool
	{
	public:
		void Reset()
		{
			m_uNextIndex = 0;
		}

		// Round-robin selection skips slots still held by the host compositor
		// and lets released slots rest as long as possible before reuse.
		template <typename IsBusyFn>
		std::optional<size_t> SelectFree( size_t uCount, IsBusyFn &&fnIsBusy )
		{
			if ( uCount == 0 )
				return std::nullopt;

			const size_t uStart = m_uNextIndex % uCount;
			for ( size_t i = 0; i < uCount; i++ )
			{
				const size_t uIndex = ( uStart + i ) % uCount;
				if ( !fnIsBusy( uIndex ) )
				{
					m_uNextIndex = ( uIndex + 1 ) % uCount;
					return uIndex;
				}
			}

			return std::nullopt;
		}

	private:
		size_t m_uNextIndex = 0;
	};
}
