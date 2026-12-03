#pragma once

// Third-person Marine for Episode 04. Extends AHavocCharacter (health, damage, replication) with a
// camera boom, sprint / crouch / aim, the KR-47 (UHavocWeaponComponent, data/weapons/kr47.json) and
// Enhanced Input built in code by UHavocPlayInput (no editor assets needed). Health and damage go
// through the server: the fire intent is sent by RPC and validated by the weapon's ICombatAuthority.
// Mesh, animation Blueprint and rifle mesh come from the item-3 roles Character.Marine,
// Character.Marine.AnimBP and Weapon.KR47 (Config/HavocAssets.ini); if a role is missing the Marine
// is still playable (invisible body) and the log says which role to fill in.
// Help: https://dev.epicgames.com/documentation/en-us/unreal-engine/enhanced-input-in-unreal-engine

#include "CoreMinimal.h"
#include "Characters/HavocCharacter.h"
#include "InputActionValue.h"
#include "HavocPlayerCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UHavocWeaponComponent;
class USkeletalMeshComponent;

UCLASS()
class MIDNIGHTHAVOC_API AHavocPlayerCharacter : public AHavocCharacter
{
    GENERATED_BODY()

public:
    AHavocPlayerCharacter();

    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void PawnClientRestart() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Havoc|Player")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Havoc|Player")
    TObjectPtr<UCameraComponent> FollowCamera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Havoc|Player")
    TObjectPtr<UHavocWeaponComponent> Weapon;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Havoc|Player")
    TObjectPtr<USkeletalMeshComponent> WeaponMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player")
    float WalkSpeed = 450.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player")
    float SprintSpeed = 750.f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player")
    float AimWalkSpeed = 250.f;

    UPROPERTY(BlueprintReadOnly, Category = "Havoc|Player")
    bool bAiming = false;

    UPROPERTY(BlueprintReadOnly, Category = "Havoc|Player")
    bool bSprinting = false;

    /** Server: put the Marine back on its feet at a transform with full health and ammo (checkpoint respawn). */
    void Revive(const FTransform& Where);

    /** Local: stop firing/aiming (menus, possessing another pawn). */
    void ReleaseInputState();

    // ---- Combat feel (#115 step 1) ----

    /** Camera kick up per shot, in degrees (hip). Aiming halves it. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player|Feel")
    float RecoilPitch = 0.45f;

    /** Random left/right camera kick per shot, in degrees. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player|Feel")
    float RecoilYawJitter = 0.18f;

    /** Share of the kick that drifts back down after you stop firing (0..1). */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Havoc|Player|Feel")
    float RecoilRecovery = 0.7f;

    /**
     * Extra cone (degrees) on top of the weapon's own spread, from stance and movement. Same formula on the server (real shot)
     * and the client (crosshair size), so the crosshair shows how accurate the next shot is.
     */
    static float StanceSpreadDegrees(bool bInAiming, bool bInCrouched, bool bInAir, float SpeedFraction, int32 BurstShots);

    /** Client: the current StanceSpreadDegrees for the HUD crosshair. */
    float GetCurrentSpreadDegrees() const;

    /** Seconds since the last confirmed hit (HUD hit marker); large when there was none. */
    float GetSecondsSinceHit() const;

    /** True when the last confirmed hit killed the target (HUD shows a red marker). */
    bool WasLastHitKill() const { return bLastHitKill; }

    /** Server -> owning client: one of your rounds hurt an enemy (and maybe killed it). */
    UFUNCTION(Client, Unreliable)
    void ClientConfirmHit(bool bKilled);

protected:
    virtual void BeginPlay() override;
    virtual void Move(const FInputActionValue& Value) override;
    virtual void Look(const FInputActionValue& Value) override;
    virtual void HandleDeath() override;
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(Server, Reliable)
    void ServerFire(int64 InputSequence, float AimYaw, float AimPitch);

    UFUNCTION(Server, Reliable)
    void ServerReload();

    UFUNCTION(Server, Reliable)
    void ServerSetSprint(bool bInSprint);

    UFUNCTION(Server, Reliable)
    void ServerSetAim(bool bInAim);

private:
    /** Where rounds start (same point on client and server). */
    FVector GetShotOrigin() const;

    /** Client: yaw/pitch from the shot origin to whatever is under the crosshair (fixes third-person parallax). */
    FRotator ComputeAimAtCrosshair() const;

    /** Client: camera kick, recovery and the small fire shake. */
    void TickRecoil(float DeltaSeconds);
    void AddShotKick();

    void ApplyAssetRoles();
    void StartFire();
    void StopFire();
    void FireOnce();
    void StartAim();
    void StopAim();
    void StartSprint();
    void StopSprint();
    void ToggleCrouch();
    void DoReload();
    void UpdateSpeed();

    bool bFireHeld = false;
    int64 NextSequence = 1;
    double LastLocalShot = -1000.0;
    float TargetArmLength = 350.f;

    // Recoil (client). PendingKick is applied smoothly over a few frames; KickTotal is what can still be recovered.
    FRotator PendingKick = FRotator::ZeroRotator;
    float KickTotalPitch = 0.f;
    float RecoverBudget = 0.f;
    FVector SmoothedSocket = FVector(0.f, 55.f, 60.f);
    int32 LocalBurstShots = 0;
    float ShakeAlpha = 0.f;
    FVector BaseSocketOffset = FVector(0.f, 55.f, 60.f);

    // Hit marker (client).
    double LastHitTime = -1000.0;
    bool bLastHitKill = false;

    // Sustained-fire bloom (server).
    int32 ServerBurstShots = 0;
    double ServerLastShotTime = -1000.0;
};
