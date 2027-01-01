#include <catch2/catch_test_macros.hpp>

#include <Lilypad/Core/Pch.h>
#include <Lilypad/Wayland/Utils/WaylandDisplay.h>
#include "WaylandServer/GamescopeActionBinding.h"
#include "gamescope-action-binding-client-protocol.h"

#include <cstring>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

using namespace lilypad;
using namespace gamescope::WaylandServer;

uint64_t get_time_in_nanos()
{
    return 0x1122334455667788ull;
}

namespace
{
    struct TriggerEvent
    {
        uint32_t uSequence;
        uint32_t uTimeLo;
        uint32_t uTimeHi;
        uint32_t uTriggerFlags;
    };

    struct ActionBindingFixture
    {
        WaylandDisplay display;
        wl_display *pClientDisplay = nullptr;
        wl_registry *pRegistry = nullptr;
        gamescope_action_binding_manager *pManager = nullptr;
        gamescope_action_binding *pClientBinding = nullptr;
        CGamescopeActionBinding *pServerBinding = nullptr;
        std::vector<TriggerEvent> events;

        static const wl_registry_listener s_RegistryListener;
        static const gamescope_action_binding_listener s_BindingListener;

        ActionBindingFixture()
        {
            int nFds[2];
            REQUIRE( socketpair( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, nFds ) == 0 );

            wl_client *pClient = nullptr;
            display.EmitAndWait( [&]
            {
                display.AddProtocol<CGamescopeActionBindingProtocol>();
                pClient = wl_client_create( display.GetWlDisplay(), nFds[0] );
            } );
            REQUIRE( pClient != nullptr );

            pClientDisplay = wl_display_connect_to_fd( nFds[1] );
            REQUIRE( pClientDisplay != nullptr );

            pRegistry = wl_display_get_registry( pClientDisplay );
            REQUIRE( pRegistry != nullptr );
            wl_registry_add_listener( pRegistry, &s_RegistryListener, this );
            Roundtrip();

            REQUIRE( pManager != nullptr );
            pClientBinding = gamescope_action_binding_manager_create_action_binding( pManager );
            REQUIRE( pClientBinding != nullptr );
            gamescope_action_binding_add_listener( pClientBinding, &s_BindingListener, this );
            Roundtrip();

            size_t uBindingCount = 0;
            display.EmitAndWait( [&]
            {
                auto bindings = CGamescopeActionBinding::GetBindings();
                uBindingCount = bindings.size();
                if ( uBindingCount == 1 )
                    pServerBinding = bindings[0];
            } );
            REQUIRE( uBindingCount == 1 );
            REQUIRE( pServerBinding != nullptr );
        }

        ~ActionBindingFixture()
        {
            if ( pClientBinding )
                gamescope_action_binding_destroy( pClientBinding );
            if ( pManager )
                gamescope_action_binding_manager_destroy( pManager );
            if ( pRegistry )
                wl_registry_destroy( pRegistry );
            if ( pClientDisplay )
            {
                wl_display_flush( pClientDisplay );
                display.OnPollIn();
                wl_display_disconnect( pClientDisplay );
            }

            display.EmitAndWait( [&] { display.Destroy(); } );
        }

        void Roundtrip()
        {
            bool bDone = false;
            static const wl_callback_listener s_CallbackListener = {
                .done = []( void *pData, wl_callback *pCb, uint32_t )
                {
                    *static_cast<bool *>( pData ) = true;
                    wl_callback_destroy( pCb );
                },
            };

            wl_callback *pCb = wl_display_sync( pClientDisplay );
            REQUIRE( pCb != nullptr );
            wl_callback_add_listener( pCb, &s_CallbackListener, &bDone );
            REQUIRE( wl_display_flush( pClientDisplay ) >= 0 );

            display.OnPollIn();

            while ( !bDone )
            {
                REQUIRE( wl_display_dispatch( pClientDisplay ) >= 0 );
            }
            REQUIRE( wl_display_get_error( pClientDisplay ) == 0 );
        }

        void Arm( uint32_t uArmFlags )
        {
            gamescope_action_binding_arm( pClientBinding, uArmFlags );
            Roundtrip();
        }

        void Disarm()
        {
            gamescope_action_binding_disarm( pClientBinding );
            Roundtrip();
        }

        bool Execute()
        {
            bool bBlockInput = false;
            display.EmitAndWait( [&]
            {
                bBlockInput = pServerBinding->Execute();
            } );
            Roundtrip();
            return bBlockInput;
        }

        bool IsArmed()
        {
            bool bArmed = false;
            display.EmitAndWait( [&]
            {
                bArmed = pServerBinding->IsArmed();
            } );
            return bArmed;
        }
    };

    const wl_registry_listener ActionBindingFixture::s_RegistryListener = {
        .global = []( void *pData, wl_registry *pReg, uint32_t uName, const char *pszInterface, uint32_t uVersion )
        {
            auto *pSelf = static_cast<ActionBindingFixture *>( pData );
            if ( strcmp( pszInterface, gamescope_action_binding_manager_interface.name ) == 0 )
            {
                pSelf->pManager = static_cast<gamescope_action_binding_manager *>(
                    wl_registry_bind( pReg, uName, &gamescope_action_binding_manager_interface, uVersion ) );
            }
        },
        .global_remove = []( void *, wl_registry *, uint32_t ) {},
    };

    const gamescope_action_binding_listener ActionBindingFixture::s_BindingListener = {
        .triggered = []( void *pData, gamescope_action_binding *, uint32_t uSequence, uint32_t uTimeLo, uint32_t uTimeHi, uint32_t uTriggerFlags )
        {
            auto *pSelf = static_cast<ActionBindingFixture *>( pData );
            pSelf->events.push_back( { uSequence, uTimeLo, uTimeHi, uTriggerFlags } );
        },
    };
}

TEST_CASE( "ActionBinding disarmed does not execute or block", "[action_binding]" )
{
    ActionBindingFixture fx;

    CHECK_FALSE( fx.IsArmed() );
    CHECK_FALSE( fx.Execute() );
    CHECK( fx.events.empty() );
}

TEST_CASE( "ActionBinding arm_flags = 0 blocks input and stays armed", "[action_binding]" )
{
    ActionBindingFixture fx;

    fx.Arm( 0 );
    CHECK( fx.IsArmed() );

    CHECK( fx.Execute() );
    CHECK( fx.IsArmed() );
    CHECK( fx.events.size() == 1 );
    if ( !fx.events.empty() )
        CHECK( fx.events[0].uTriggerFlags == GAMESCOPE_ACTION_BINDING_TRIGGER_FLAG_KEYBOARD );

    CHECK( fx.Execute() );
    CHECK( fx.IsArmed() );
    CHECK( fx.events.size() == 2 );
}

TEST_CASE( "ActionBinding NO_BLOCK does not block input and stays armed", "[action_binding]" )
{
    ActionBindingFixture fx;

    fx.Arm( GAMESCOPE_ACTION_BINDING_ARM_FLAG_NO_BLOCK );
    CHECK( fx.IsArmed() );

    CHECK_FALSE( fx.Execute() );
    CHECK( fx.IsArmed() );
    CHECK( fx.events.size() == 1 );
    if ( !fx.events.empty() )
        CHECK( fx.events[0].uTriggerFlags == GAMESCOPE_ACTION_BINDING_TRIGGER_FLAG_KEYBOARD );

    CHECK_FALSE( fx.Execute() );
    CHECK( fx.IsArmed() );
    CHECK( fx.events.size() == 2 );
}

TEST_CASE( "ActionBinding ONE_SHOT blocks input and disarms after trigger", "[action_binding]" )
{
    ActionBindingFixture fx;

    fx.Arm( GAMESCOPE_ACTION_BINDING_ARM_FLAG_ONE_SHOT );
    CHECK( fx.IsArmed() );

    CHECK( fx.Execute() );
    CHECK_FALSE( fx.IsArmed() );
    CHECK( fx.events.size() == 1 );

    // Disarmed binding must not fire again.
    CHECK_FALSE( fx.Execute() );
    CHECK( fx.events.size() == 1 );
}

TEST_CASE( "ActionBinding ONE_SHOT | NO_BLOCK does not block input and disarms after trigger", "[action_binding]" )
{
    ActionBindingFixture fx;

    fx.Arm( GAMESCOPE_ACTION_BINDING_ARM_FLAG_ONE_SHOT | GAMESCOPE_ACTION_BINDING_ARM_FLAG_NO_BLOCK );
    CHECK( fx.IsArmed() );

    CHECK_FALSE( fx.Execute() );
    CHECK_FALSE( fx.IsArmed() );
    CHECK( fx.events.size() == 1 );

    // Disarmed binding must not fire again.
    CHECK_FALSE( fx.Execute() );
    CHECK( fx.events.size() == 1 );
}
