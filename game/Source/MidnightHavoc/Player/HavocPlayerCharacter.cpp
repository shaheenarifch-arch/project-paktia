#include "Player/HavocPlayerCharacter.h"

#include "GameFramework/PlayerController.h"

#include "Assets/HavocAssetSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Combat/HavocWeaponComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/HavocEventSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "Input/HavocPlayInput.h"
#include "Player/HavocPlaySettings.h"

AHavocPlayerCharacter::AHavocPlayerCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    // Shooter-style third person: the body follows where the camera looks.
    bUseControllerRotationYaw = true;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
    GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
    GetCharacterMovement()->MaxWalkSpeedCrouched = 220.f;
    // Snappier starts and stops (less "ice skating"), and the Kharg slopes count as walkable.
    GetCharacterMovement()->MaxAcceleration = 2400.f;
    GetCharacterMovement()->BrakingDecelerationWalking = 2400.f;
    GetCharacterMovement()->GroundFriction = 8.f;
    GetCharacterMovement()->SetWalkableFloorAngle(50.f);

    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(RootComponent);
    CameraBoom->TargetArmLength = TargetArmLength;
    CameraBoom->SocketOffset = BaseSocketOffset;
    CameraBoom->bUsePawnControlRotation = true;
    // Position lag only (smooth follow); no rotation lag, so aiming stays direct.
    CameraBoom->bEnableCameraLag = true;
    CameraBoom->CameraLagSpeed = 18.f;
    CameraBoom->bEnableCameraRotationLag = false;
    // Pull the camera in when a wall, tank or jetty is behind the Marine.
    CameraBoom->bDoCollisionTest = true;
    CameraBoom->ProbeSize = 14.f;

    FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    FollowCamera->bUsePawnControlRotation = false;

    Weapon = CreateDefaultSubobject<UHavocWeaponComponent>(TEXT("Weapon"));

    WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
    WeaponMesh->SetupAttachment(GetMesh(), TEXT("hand_r"));
    WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AHavocPlayerCharacter::BeginPlay()
{
    Super::BeginPlay();
    ApplyAssetRoles();
}

void AHavocPlayerCharacter::ApplyAssetRoles()
{
    const UGameInstance* GI = GetGameInstance();
    const UHavocAssetSubsystem* Assets = GI ? GI->GetSubsystem<UHavocAssetSubsystem>() : nullptr;
    if (!Assets)
    {
        return;
    }
    if (USkeletalMesh* Body = Assets->LoadAs<USkeletalMesh>(TEXT("Character.Marine")))
    {
        GetMesh()->SetSkeletalMesh(Body);
        GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
        GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
        if (UClass* Anim = Cast<UClass>(Assets->LoadAsset(TEXT("Character.Marine.AnimBP"))))
        {
            GetMesh()->SetAnimInstanceClass(Anim);
        }
    }
    if (USkeletalMesh* Rifle = Assets->LoadAs<USkeletalMesh>(TEXT("Weapon.KR47")))
    {
        WeaponMesh->SetSkeletalMesh(Rifle);
    }
}

void AHavocPlayerCharacter::PawnClientRestart()
{
    Super::PawnClientRestart();
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        if (const UGameInstance* GI = GetGameInstance())
        {
            if (const UHavocPlayInput* Input = GI->GetSubsystem<UHavocPlayInput>())
            {
                Input->ApplyContexts(PC, Input->FootContext, 1);
            }
        }
    }
}

void AHavocPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    // Deliberately not calling AHavocCharacter's version: it binds designer-assigned actions only.
    ACharacter::SetupPlayerInputComponent(PlayerInputComponent);

    UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    const UGameInstance* GI = GetGameInstance();
    const UHavocPlayInput* Input = GI ? GI->GetSubsystem<UHavocPlayInput>() : nullptr;
    if (!Enhanced || !Input)
    {
        UE_LOG(LogTemp, Error, TEXT("AHavocPlayerCharacter: Enhanced Input is not the default input component. Set DefaultInputComponentClass in DefaultInput.ini."));
        return;
    }

    Enhanced->BindAction(Input->MoveAction, ETriggerEvent::Triggered, this, &AHavocPlayerCharacter::Move);
    Enhanced->BindAction(Input->LookAction, ETriggerEvent::Triggered, this, &AHavocPlayerCharacter::Look);
    Enhanced->BindAction(Input->JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
    Enhanced->BindAction(Input->JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
    Enhanced->BindAction(Input->SprintAction, ETriggerEvent::Started, this, &AHavocPlayerCharacter::StartSprint);
    Enhanced->BindAction(Input->SprintAction, ETriggerEvent::Completed, this, &AHavocPlayerCharacter::StopSprint);
    Enhanced->BindAction(Input->CrouchAction, ETriggerEvent::Started, this, &AHavocPlayerCharacter::ToggleCrouch);
    Enhanced->BindAction(Input->AimAction, ETriggerEvent::Started, this, &AHavocPlayerCharacter::StartAim);
    Enhanced->BindAction(Input->AimAction, ETriggerEvent::Completed, this, &AHavocPlayerCharacter::StopAim);
    Enhanced->BindAction(Input->FireAction, ETriggerEvent::Started, this, &AHavocPlayerCharacter::StartFire);
    Enhanced->BindAction(Input->FireAction, ETriggerEvent::Completed, this, &AHavocPlayerCharacter::StopFire);
    Enhanced->BindAction(Input->ReloadAction, ETriggerEvent::Started, this, &AHavocPlayerCharacter::DoReload);
}

void AHavocPlayerCharacter::Move(const FInputActionValue& Value)
{
    if (IsDead() || !Controller)
    {
        return;
    }
    const FVector2D Movement = Value.Get<FVector2D>();
    const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
    AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Movement.Y);
    AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Movement.X);
}

void AHavocPlayerCharacter::Look(const FInputActionValue& Value)
{
    FVector2D LookInput = Value.Get<FVector2D>();
    float Scale = 1.f;
    if (const UGameInstance* GI = GetGameInstance())
    {
        if (const UHavocPlaySettings* Settings = GI->GetSubsystem<UHavocPlaySettings>())
        {
            Scale = Settings->LookSensitivity;
        }
    }
    if (bAiming)
    {
        Scale *= 0.6f;
    }
    AddControllerYawInput(LookInput.X * Scale);
    AddControllerPitchInput(LookInput.Y * Scale);
}

void AHavocPlayerCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsLocallyControlled())
    {
        const float Goal = bAiming ? 180.f : TargetArmLength;
        CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, Goal, DeltaSeconds, 12.f);
        FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, bAiming ? 60.f : 90.f, DeltaSeconds, 12.f));
        if (bFireHeld)
        {
            FireOnce();
        }
        TickRecoil(DeltaSeconds);
    }
}

void AHavocPlayerCharacter::StartFire() { bFireHeld = !IsDead(); }
void AHavocPlayerCharacter::StopFire() { bFireHeld = false; }

void AHavocPlayerCharacter::FireOnce()
{
    const UWorld* World = GetWorld();
    if (!World || !Controller || IsDead())
    {
        return;
    }
    // Throttle on the client so we do not flood the server; the server validates again.
    if (World->GetTimeSeconds() - LastLocalShot < Weapon->FireInterval)
    {
        return;
    }
    if (Weapon->bReloading || Weapon->AmmoInMagazine <= 0)
    {
        if (Weapon->AmmoInMagazine <= 0 && !Weapon->bReloading)
        {
            DoReload();
        }
        return;
    }
    LastLocalShot = World->GetTimeSeconds();
    // Aim from the muzzle height at the point under the crosshair, so rounds land where the crosshair is.
    const FRotator Aim = ComputeAimAtCrosshair();
    ServerFire(NextSequence++, Aim.Yaw, Aim.Pitch);
    AddShotKick();
}

FVector AHavocPlayerCharacter::GetShotOrigin() const
{
    return GetActorLocation() + FVector(0.f, 0.f, BaseEyeHeight);
}

FRotator AHavocPlayerCharacter::ComputeAimAtCrosshair() const
{
    const FRotator ControlRot = Controller ? Controller->GetControlRotation() : GetActorRotation();
    const UWorld* World = GetWorld();
    if (!World || !FollowCamera)
    {
        return ControlRot;
    }
    const FVector Dir = ControlRot.Vector();
    const FVector CamLoc = FollowCamera->GetComponentLocation();
    // Start the camera ray level with the Marine so nothing between the camera and the Marine is picked.
    const float Ahead = FMath::Max(0.f, static_cast<float>(FVector::DotProduct(GetActorLocation() - CamLoc, Dir)));
    const FVector Start = CamLoc + Dir * Ahead;
    const FVector End = Start + Dir * Weapon->Range;

    FCollisionQueryParams Params(SCENE_QUERY_STAT(HavocCrosshair), /*bTraceComplex*/ false, this);
    FHitResult Hit;
    const FVector Target = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) ? FVector(Hit.ImpactPoint) : End;

    const FVector ToTarget = Target - GetShotOrigin();
    // Very close targets (or a wall hugging the camera) would bend the shot sideways: keep the plain camera aim then.
    if (ToTarget.SizeSquared() < FMath::Square(100.f) || FVector::DotProduct(ToTarget.GetSafeNormal(), Dir) < 0.5f)
    {
        return ControlRot;
    }
    return ToTarget.Rotation();
}

float AHavocPlayerCharacter::StanceSpreadDegrees(bool bInAiming, bool bInCrouched, bool bInAir, float SpeedFraction, int32 BurstShots)
{
    // Abstract game-balance values (degrees of cone), not real weapon figures.
    float Spread = bInAiming ? 0.f : 1.0f;
    Spread += FMath::Clamp(SpeedFraction, 0.f, 1.f) * (bInAiming ? 0.6f : 1.5f);
    Spread += FMath::Min(BurstShots * 0.1f, bInAiming ? 0.6f : 1.2f);
    if (bInAir)
    {
        Spread += 2.5f;
    }
    if (bInCrouched)
    {
        Spread *= 0.7f;
    }
    return FMath::Max(0.f, Spread);
}

float AHavocPlayerCharacter::GetCurrentSpreadDegrees() const
{
    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const float SpeedFraction = SprintSpeed > 0.f ? static_cast<float>(GetVelocity().Size2D()) / SprintSpeed : 0.f;
    return StanceSpreadDegrees(bAiming, bIsCrouched, Move && Move->IsFalling(), SpeedFraction, LocalBurstShots);
}

float AHavocPlayerCharacter::GetSecondsSinceHit() const
{
    const UWorld* World = GetWorld();
    return World ? static_cast<float>(World->GetTimeSeconds() - LastHitTime) : 1000.f;
}

void AHavocPlayerCharacter::ClientConfirmHit_Implementation(bool bKilled)
{
    if (const UWorld* World = GetWorld())
    {
        LastHitTime = World->GetTimeSeconds();
        bLastHitKill = bKilled;
    }
}

void AHavocPlayerCharacter::AddShotKick()
{
    const float Scale = bAiming ? 0.5f : 1.f;
    PendingKick.Pitch += RecoilPitch * Scale;
    PendingKick.Yaw += FMath::FRandRange(-1.f, 1.f) * RecoilYawJitter * Scale;
    RecoverBudget = 0.f; // firing again cancels the drift back down
    ++LocalBurstShots;

    bool bReduce = false;
    if (const UGameInstance* GI = GetGameInstance())
    {
        if (const UHavocPlaySettings* Settings = GI->GetSubsystem<UHavocPlaySettings>())
        {
            bReduce = Settings->bReduceFlashes;
        }
    }
    ShakeAlpha = bReduce ? 0.f : 1.f;
}

void AHavocPlayerCharacter::TickRecoil(float DeltaSeconds)
{
    const UWorld* World = GetWorld();
    AController* C = Controller;
    if (!World || !C)
    {
        return;
    }
    const double SinceShot = World->GetTimeSeconds() - LastLocalShot;

    // 1) Apply the kick over a few frames (feels like a push, not a teleport).
    FRotator Step = FRotator::ZeroRotator;
    if (!PendingKick.IsNearlyZero(0.001f))
    {
        const float Portion = FMath::Min(1.f, DeltaSeconds * 25.f);
        Step = PendingKick * Portion;
        PendingKick -= Step;
        KickTotalPitch += static_cast<float>(Step.Pitch);
    }

    // 2) After firing stops, drift most of the climb back down (the player's own aim corrections are kept).
    if (!bFireHeld && SinceShot > 0.15 && KickTotalPitch > 0.f)
    {
        RecoverBudget = KickTotalPitch * RecoilRecovery;
        KickTotalPitch = 0.f;
    }
    if (RecoverBudget > 0.f)
    {
        const float Down = FMath::Min(RecoverBudget, DeltaSeconds * 10.f);
        RecoverBudget -= Down;
        Step.Pitch -= Down;
    }

    if (!Step.IsNearlyZero(0.0001f))
    {
        FRotator Rot = C->GetControlRotation();
        Rot.Pitch = FMath::ClampAngle(Rot.Pitch + Step.Pitch, -80.0, 80.0);
        Rot.Yaw += Step.Yaw;
        C->SetControlRotation(Rot);
    }

    // 3) Sustained-fire bloom resets after a short pause.
    if (SinceShot > Weapon->FireInterval * 2.5f)
    {
        LocalBurstShots = 0;
    }

    // 4) Camera: shoulder closer while aiming, plus a small shake on each shot (off with Reduce flashes).
    const FVector Goal = bAiming ? FVector(0.f, 42.f, 52.f) : BaseSocketOffset;
    SmoothedSocket = FMath::VInterpTo(SmoothedSocket, Goal, DeltaSeconds, 12.f);
    ShakeAlpha = FMath::Max(0.f, ShakeAlpha - DeltaSeconds * 12.f);
    const FVector Shake = ShakeAlpha > 0.f
        ? FVector(0.f, FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 1.5f * ShakeAlpha
        : FVector::ZeroVector;
    CameraBoom->SocketOffset = SmoothedSocket + Shake;
}

void AHavocPlayerCharacter::ServerFire_Implementation(int64 InputSequence, float AimYaw, float AimPitch)
{
    if (IsDead())
    {
        return;
    }
    // Sustained-fire bloom: shots in quick succession widen the cone a little.
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    ServerBurstShots = (Now - ServerLastShotTime) < Weapon->FireInterval * 2.5f ? ServerBurstShots + 1 : 0;
    // Aiming tightens the cone; the hip, moving, jumping and long bursts loosen it; crouching steadies it.
    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const float SpeedFraction = SprintSpeed > 0.f ? static_cast<float>(GetVelocity().Size2D()) / SprintSpeed : 0.f;
    const float Extra = StanceSpreadDegrees(bAiming, bIsCrouched, Move && Move->IsFalling(), SpeedFraction, ServerBurstShots);
    if (Weapon->TryFireFromAim(GetShotOrigin(), AimYaw, AimPitch, InputSequence, Extra))
    {
        ServerLastShotTime = Now;
    }
}

void AHavocPlayerCharacter::DoReload()
{
    if (!IsDead())
    {
        ServerReload();
    }
}

void AHavocPlayerCharacter::ServerReload_Implementation()
{
    Weapon->StartReload();
}

void AHavocPlayerCharacter::StartAim() { bAiming = true; UpdateSpeed(); ServerSetAim(true); }
void AHavocPlayerCharacter::StopAim() { bAiming = false; UpdateSpeed(); ServerSetAim(false); }

void AHavocPlayerCharacter::ServerSetAim_Implementation(bool bInAim)
{
    // The server needs the same aim state for the walk speed (no movement corrections) and the shot cone.
    bAiming = bInAim;
    UpdateSpeed();
}

void AHavocPlayerCharacter::StartSprint()
{
    bSprinting = true;
    UpdateSpeed();
    ServerSetSprint(true);
}

void AHavocPlayerCharacter::StopSprint()
{
    bSprinting = false;
    UpdateSpeed();
    ServerSetSprint(false);
}

void AHavocPlayerCharacter::ServerSetSprint_Implementation(bool bInSprint)
{
    bSprinting = bInSprint;
    UpdateSpeed();
}

void AHavocPlayerCharacter::UpdateSpeed()
{
    float Speed = WalkSpeed;
    if (bAiming)
    {
        Speed = AimWalkSpeed;
    }
    else if (bSprinting && !bIsCrouched)
    {
        Speed = SprintSpeed;
    }
    GetCharacterMovement()->MaxWalkSpeed = Speed;
}

void AHavocPlayerCharacter::ToggleCrouch()
{
    if (bIsCrouched)
    {
        UnCrouch();
    }
    else
    {
        Crouch();
    }
}

void AHavocPlayerCharacter::ReleaseInputState()
{
    bFireHeld = false;
    bAiming = false;
    bSprinting = false;
    PendingKick = FRotator::ZeroRotator;
    KickTotalPitch = 0.f;
    RecoverBudget = 0.f;
    LocalBurstShots = 0;
    UpdateSpeed();
}

void AHavocPlayerCharacter::HandleDeath()
{
    ReleaseInputState();
    GetCharacterMovement()->DisableMovement();
    GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
    GetMesh()->SetSimulatePhysics(true);
    if (const UGameInstance* GI = GetGameInstance())
    {
        if (UHavocEventSubsystem* Events = GI->GetSubsystem<UHavocEventSubsystem>())
        {
            Events->Publish(TEXT("player:died"), TEXT("{}"));
        }
    }
}

void AHavocPlayerCharacter::Revive(const FTransform& Where)
{
    bIsDead = false;
    Health = MaximumHealth;
    GetMesh()->SetSimulatePhysics(false);
    GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
    GetMesh()->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    SetActorTransform(Where, false, nullptr, ETeleportType::TeleportPhysics);
    Weapon->InitializeFromData();
}
