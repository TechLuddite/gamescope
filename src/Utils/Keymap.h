#pragma once

#include <xkbcommon/xkbcommon.h>

namespace gamescope
{
    // The keymap libxkbcommon was built to default to. XKB_DEFAULT_* is left out,
    // as this is what gets used when the names from there do not compile.
    inline xkb_keymap *CompileDefaultKeymap()
    {
        xkb_context *pContext = xkb_context_new( XKB_CONTEXT_NO_ENVIRONMENT_NAMES );
        if ( !pContext )
            return nullptr;

        xkb_keymap *pKeymap = xkb_keymap_new_from_names( pContext, nullptr, XKB_KEYMAP_COMPILE_NO_FLAGS );
        xkb_context_unref( pContext );
        return pKeymap;
    }
}
