#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <optional>
#include <string>

#include <linux/input-event-codes.h>

#include "Utils/Defer.h"
#include "Utils/Keymap.h"

using namespace gamescope;

TEST_CASE("Utils/Keymap", "[keymap]") {
    SECTION("default keymap ignores a layout that does not compile") {
        std::optional<std::string> oPrevLayout;
        if ( const char *pszPrev = getenv( "XKB_DEFAULT_LAYOUT" ) )
            oPrevLayout = pszPrev;

        defer(
            if ( oPrevLayout )
                setenv( "XKB_DEFAULT_LAYOUT", oPrevLayout->c_str(), 1 );
            else
                unsetenv( "XKB_DEFAULT_LAYOUT" );
        );

        setenv( "XKB_DEFAULT_LAYOUT", "gamescope-no-such-layout", 1 );

        // What a keymap built from the environment runs into.
        xkb_context *pContext = xkb_context_new( XKB_CONTEXT_NO_FLAGS );
        REQUIRE( pContext != nullptr );
        REQUIRE( xkb_keymap_new_from_names( pContext, nullptr, XKB_KEYMAP_COMPILE_NO_FLAGS ) == nullptr );
        xkb_context_unref( pContext );

        xkb_keymap *pKeymap = CompileDefaultKeymap();
        REQUIRE( pKeymap != nullptr );
        REQUIRE( xkb_keymap_num_layouts( pKeymap ) >= 1 );

        xkb_state *pState = xkb_state_new( pKeymap );
        REQUIRE( pState != nullptr );
        REQUIRE( xkb_state_key_get_one_sym( pState, KEY_A + 8 ) != XKB_KEY_NoSymbol );

        xkb_state_unref( pState );
        xkb_keymap_unref( pKeymap );
    }
}
