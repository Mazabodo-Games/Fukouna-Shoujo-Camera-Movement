#include "PluginStdAfx.h"
#include "PlayerComponent.h"

#include <CryAnimation/ICryMannequin.h>
#include <Mannequin/Serialization.h>

// Code Modification - Mannequin Movement Mode: Expose the Player movement source as a clearly named dropdown in procedural-clip properties.
SERIALIZATION_ENUM_BEGIN(EPlayerAnimationMovementMode, "PlayerAnimationMovementMode")
SERIALIZATION_ENUM(EPlayerAnimationMovementMode::CodeDriven, "CodeDriven", "Code Driven")
SERIALIZATION_ENUM(EPlayerAnimationMovementMode::RootMotion, "RootMotion", "Root Motion")
SERIALIZATION_ENUM_END()

struct SPlayerMovementModeParams final : public IProceduralParams
{
	SPlayerMovementModeParams()
		: mode(EPlayerAnimationMovementMode::CodeDriven)
	{
	}

	virtual void Serialize(Serialization::IArchive& archive) override
	{
		archive(mode, "Mode", "Movement Mode");
	}

	virtual void GetExtraDebugInfo(StringWrapper& extraInfoOut) const override
	{
		extraInfoOut = mode == EPlayerAnimationMovementMode::RootMotion ? "Root Motion" : "Code Driven";
	}

	EPlayerAnimationMovementMode mode;
};

class CPlayerProceduralClipMovementMode final : public TProceduralClip<SPlayerMovementModeParams>
{
public:
	virtual void OnEnter(float blendTime, float duration, const SPlayerMovementModeParams& params) override
	{
		m_requestId = 0;
		if (m_entity)
		{
			if (CPlayerComponent* pPlayer = m_entity->GetComponent<CPlayerComponent>())
				m_requestId = pPlayer->RequestAnimationMovementMode(params.mode);
		}
	}

	virtual void OnExit(float blendTime) override
	{
		if (m_requestId != 0 && m_entity)
		{
			if (CPlayerComponent* pPlayer = m_entity->GetComponent<CPlayerComponent>())
				pPlayer->CancelAnimationMovementModeRequest(m_requestId);
		}
		m_requestId = 0;
	}

	virtual void Update(float timePassed) override
	{
	}

private:
	uint32 m_requestId = 0;
};

void RegisterPlayerProceduralClips(IProceduralClipFactory& factory)
{
	// Code Modification - Persistent Mannequin Factory Registration: Sandbox retains the factory across Game Mode runs, so registering the same type again rejects the new animation setup.
	// The factory outlives player entities; one process-lifetime registration remains valid for every Action Controller reconstructed after an editor reset.
	static bool s_registered = false;
	if (!s_registered)
	{
		factory.Register<CPlayerProceduralClipMovementMode, SPlayerMovementModeParams>("MovementMode");
		s_registered = true;
	}
	// End of Code Modification - Persistent Mannequin Factory Registration
}
// End of Code Modification - Mannequin Movement Mode
