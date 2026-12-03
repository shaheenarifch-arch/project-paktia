// Automation tests for the on-foot controls and combat feel (#115 step 1).
// They check the shot-cone rules (AHavocPlayerCharacter::StanceSpreadDegrees, used by the server shot and the HUD
// crosshair) and the short gamepad key names shown on the How to play screen.
// The feel itself (camera, recoil, hit marker) is the manual checklist in game/README.md "Controls and combat feel".
// Run: Tools > Session Frontend > Automation, filter "MidnightHavoc.Controls".

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Input/HavocPlayInput.h"
#include "Player/HavocPlayerCharacter.h"

#define HAVOC_CONTROLS_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHavocStanceSpreadTest, "MidnightHavoc.Controls.StanceSpread", HAVOC_CONTROLS_TEST_FLAGS)

bool FHavocStanceSpreadTest::RunTest(const FString& Parameters)
{
    using P = AHavocPlayerCharacter;
    const float AimStill = P::StanceSpreadDegrees(true, false, false, 0.f, 0);
    const float HipStill = P::StanceSpreadDegrees(false, false, false, 0.f, 0);
    const float HipRunning = P::StanceSpreadDegrees(false, false, false, 1.f, 0);
    const float HipJumping = P::StanceSpreadDegrees(false, false, true, 0.f, 0);
    const float HipCrouched = P::StanceSpreadDegrees(false, true, false, 0.f, 0);
    const float HipBurst = P::StanceSpreadDegrees(false, false, false, 0.f, 8);
    const float HipLongBurst = P::StanceSpreadDegrees(false, false, false, 0.f, 100);

    TestEqual(TEXT("aimed and still adds no extra cone"), AimStill, 0.f);
    TestTrue(TEXT("hip is looser than aimed"), HipStill > AimStill);
    TestTrue(TEXT("running is looser than standing"), HipRunning > HipStill);
    TestTrue(TEXT("jumping is looser than standing"), HipJumping > HipStill);
    TestTrue(TEXT("crouching steadies the shot"), HipCrouched < HipStill);
    TestTrue(TEXT("sustained fire blooms"), HipBurst > HipStill);
    TestTrue(TEXT("bloom is capped"), HipLongBurst <= HipStill + 1.2f + KINDA_SMALL_NUMBER);
    TestTrue(TEXT("never negative"), P::StanceSpreadDegrees(true, true, false, -5.f, 0) >= 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHavocGamepadKeyNamesTest, "MidnightHavoc.Controls.GamepadKeyNames", HAVOC_CONTROLS_TEST_FLAGS)

bool FHavocGamepadKeyNamesTest::RunTest(const FString& Parameters)
{
    // The How to play screen shows these short names next to the keyboard keys ("(pad: ...)").
    TestEqual(TEXT("left stick"), UHavocPlayInput::KeyName(EKeys::Gamepad_Left2D), FString(TEXT("Left stick")));
    TestEqual(TEXT("right stick"), UHavocPlayInput::KeyName(EKeys::Gamepad_Right2D), FString(TEXT("Right stick")));
    TestEqual(TEXT("aim"), UHavocPlayInput::KeyName(EKeys::Gamepad_LeftTrigger), FString(TEXT("LT")));
    TestEqual(TEXT("fire"), UHavocPlayInput::KeyName(EKeys::Gamepad_RightTrigger), FString(TEXT("RT")));
    TestEqual(TEXT("jump"), UHavocPlayInput::KeyName(EKeys::Gamepad_FaceButton_Bottom), FString(TEXT("Gamepad A")));
    TestEqual(TEXT("crouch"), UHavocPlayInput::KeyName(EKeys::Gamepad_FaceButton_Right), FString(TEXT("Gamepad B")));
    TestEqual(TEXT("reload"), UHavocPlayInput::KeyName(EKeys::Gamepad_FaceButton_Top), FString(TEXT("Gamepad Y")));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
