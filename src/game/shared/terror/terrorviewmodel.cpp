//--------------------------------------------------------------------------------------------------------
// Copyright 2007 Turtle Rock Studios, Inc.

#include "cbase.h"
#include "terrorviewmodel.h"

#ifdef CLIENT_DLL
#include "bone_setup.h"
#include "prediction.h"
#include "hud.h"
#include "view_shared.h"
#include "iviewrender.h"
#include "view.h"
#include "ivieweffects.h"
#include "input.h"
#include "model_types.h"
#include "toolframework/itoolframework.h"
#include "toolframework_client.h"
#endif

#include "terroractivities.h"
#ifdef CLIENT_DLL
#include "clientterrorplayer.h"
#else
#include "terrorplayer.h"
#endif
#include "weapons/terrorweapon.h"
#include "weapons/viewmodelactivities.h"
#include "shaderapi/ishaderapi.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
extern ConVar r_drawviewmodel;
ConVar vm_draw_addon( "vm_draw_addon", "1" );
#endif


//--------------------------------------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( predicted_viewmodel, CTerrorViewModel );
PRECACHE_REGISTER( predicted_viewmodel );

IMPLEMENT_NETWORKCLASS_ALIASED( TerrorViewModel, DT_TerrorViewModel )

BEGIN_NETWORK_TABLE( CTerrorViewModel, DT_TerrorViewModel )
END_NETWORK_TABLE()

#define MOLOTOV_PARTICLE_EFFECT_NAME "weapon_molotov_fp"
#define MOLOTOV2_PARTICLE_EFFECT_NAME "weapon_molotov_fp_wick"
#define PIPE_BOMB_PARTICLE_EFFECT_NAME "weapon_pipebomb_fuse_fp"


//--------------------------------------------------------------------------------------------------------
CTerrorViewModel::CTerrorViewModel()
{
}


//--------------------------------------------------------------------------------------------------------
CTerrorViewModel::~CTerrorViewModel()
{
}


//--------------------------------------------------------------------------------------------------------
void CTerrorViewModel::Precache( void )
{
	PrecacheParticleSystem( MOLOTOV_PARTICLE_EFFECT_NAME );
	PrecacheParticleSystem( MOLOTOV2_PARTICLE_EFFECT_NAME );
	PrecacheParticleSystem( PIPE_BOMB_PARTICLE_EFFECT_NAME );

	BaseClass::Precache();
}


//--------------------------------------------------------------------------------------------------------
CTerrorWeapon *CTerrorViewModel::GetOwningTerrorWeapon( void )
{
	return assert_cast< CTerrorWeapon * >(GetOwningWeapon());
}


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
int CTerrorViewModel::DrawModel( int flags, const RenderableInstance_t &instance )
{
	unsigned int mask = 0;

	if ( flags & STUDIO_RENDER )
	{
		mask = VIEWMODEL_GLOW_BIT;
	}

	if ( mask != 0 )
	{
		CMatRenderContextPtr pRenderContext( materials );
		ShaderStencilState_t state;
		state.m_bEnable = true;
		state.m_nWriteMask = mask;
		state.m_nReferenceValue = mask;
		state.m_CompareFunc = SHADER_STENCILFUNC_ALWAYS;
		state.m_PassOp = SHADER_STENCILOP_SET_TO_REFERENCE;
		state.m_FailOp = SHADER_STENCILOP_KEEP;
		state.m_ZFailOp = SHADER_STENCILOP_KEEP;
		pRenderContext->SetStencilState( state );
	}

	if ( flags && vm_draw_addon.GetBool() )
	{
		if ( m_viewmodelAddon )
		{
			// Determine blending amount and tell engine
			float blend = (float)( instance.m_nAlpha / 255.0f );

			// Totally gone
			if ( blend <= 0.0f )
				return 0;

			// Tell engine
			render->SetBlend( blend );

			float color[3];
			GetColorModulation( color );
			render->SetColorModulation(	color );

			m_viewmodelAddon->DrawModel( flags | STUDIO_DONOTMODIFYSTENCILSTATE, instance );
		}
	}

	if ( flags )
	{
		flags |= STUDIO_DONOTMODIFYSTENCILSTATE;
	}
	int ret = BaseClass::DrawModel( flags, instance );

	if ( mask != 0 )
	{
		CMatRenderContextPtr pRenderContext( materials );
		ShaderStencilState_t state;
		state.m_bEnable = false;
		pRenderContext->SetStencilState( state );
	}

	return ret;
}
#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CTerrorViewModel::OnNewParticleEffect( const char *pszParticleName, CNewParticleEffect *pNewParticleEffect )
{
	C_BasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( pPlayer )
	{
		pNewParticleEffect->SetDrawOnlyForSplitScreenUser( pPlayer->GetSplitScreenPlayerSlot() ); 
	}
	if ( FStrEq( pszParticleName, MOLOTOV_PARTICLE_EFFECT_NAME ) )
	{
		m_viewmodelParticleEffect = pNewParticleEffect;
	}
	else if ( FStrEq( pszParticleName, MOLOTOV2_PARTICLE_EFFECT_NAME ) )
	{
		m_viewmodelParticleEffect2 = pNewParticleEffect;
	}
	else if ( FStrEq( pszParticleName, PIPE_BOMB_PARTICLE_EFFECT_NAME ) )
	{
		m_viewmodelParticleEffect = pNewParticleEffect;
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CTerrorViewModel::OnParticleEffectDeleted( CNewParticleEffect *pParticleEffect )
{
	BaseClass::OnParticleEffectDeleted( pParticleEffect );

	if ( m_viewmodelParticleEffect == pParticleEffect )
	{
		m_viewmodelParticleEffect = NULL;
	}
	else if ( m_viewmodelParticleEffect2 == pParticleEffect )
	{
		m_viewmodelParticleEffect2 = NULL;
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CTerrorViewModel::UpdateParticles( int nSlot )
{
	CTerrorWeapon *weapon = GetOwningTerrorWeapon();
	CSWeaponID weaponID = (weapon) ? weapon->GetWeaponID() : WEAPON_NONE;
	CTerrorPlayer *player = ToTerrorPlayer( GetOwner() );
	if ( !player )
		return;

	bool shouldDrawPlayer = (player->IsInThirdPersonView() || ::input->CAM_IsThirdPerson(nSlot)) && !player->IsIncapacitated() && !player->IsHangingFromLedge();
	bool visible = r_drawviewmodel.GetBool() && player && !shouldDrawPlayer;

	if ( visible && weaponID == WEAPON_MOLOTOV )
	{
		if ( !m_viewmodelParticleEffect.IsValid() )
		{
			DispatchParticleEffect( MOLOTOV_PARTICLE_EFFECT_NAME, PATTACH_POINT_FOLLOW, this, "Wick" );
		}
		if ( !m_viewmodelParticleEffect2.IsValid() )
		{
			DispatchParticleEffect( MOLOTOV2_PARTICLE_EFFECT_NAME, PATTACH_POINT_FOLLOW, this, "Wick" );
		}
	}
	else if ( visible && weaponID == WEAPON_PIPE_BOMB )
	{
		if ( !m_viewmodelParticleEffect.IsValid() )
		{
			DispatchParticleEffect( PIPE_BOMB_PARTICLE_EFFECT_NAME, PATTACH_POINT_FOLLOW, this, "Fuse" );
		}
		if ( m_viewmodelParticleEffect2.IsValid() )
		{
			m_viewmodelParticleEffect2->StopEmission( false, true );
			m_viewmodelParticleEffect2->SetRemoveFlag();
			m_viewmodelParticleEffect2 = NULL;
		}
	}
	else
	{
		if ( m_viewmodelParticleEffect.IsValid() )
		{
			m_viewmodelParticleEffect->StopEmission( false, true );
			m_viewmodelParticleEffect->SetRemoveFlag();
			m_viewmodelParticleEffect = NULL;
		}
		if ( m_viewmodelParticleEffect2.IsValid() )
		{
			m_viewmodelParticleEffect2->StopEmission( false, true );
			m_viewmodelParticleEffect2->SetRemoveFlag();
			m_viewmodelParticleEffect2 = NULL;
		}
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL


bool CTerrorViewModel::Simulate( void )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD_ENT( C_TerrorPlayer::GetLocalPlayerSpectatingTargetOrTargetIfNone( ToTerrorPlayer( GetOwner() ) ) );
	// ASSERT_LOCAL_PLAYER_RESOLVABLE();
	int nSlot = GET_ACTIVE_SPLITSCREEN_SLOT();
	UpdateParticles( nSlot );
	BaseClass::Simulate();
	return true;
}
#endif


//--------------------------------------------------------------------------------------------------------
void CTerrorViewModel::CalcViewModelLag( Vector& origin, QAngle& angles, QAngle& original_angles )
{
	BaseClass::CalcViewModelLag( origin, angles, original_angles );
}


//--------------------------------------------------------------------------------------------------------
void CTerrorViewModel::CalcViewModelView( CBasePlayer *owner, const Vector& eyePosition, const QAngle& eyeAngles )
{
#if defined( CLIENT_DLL )
	QAngle vmangoriginal = eyeAngles;
	QAngle vmangles = eyeAngles;
	Vector vmorigin = eyePosition;

	if ( !prediction->InPrediction() )
	{
		CalcPoseParameters( owner );
		UpdateFidget( owner );
	}

	CalcViewModelLag( vmorigin, vmangles, vmangoriginal );

	if ( !prediction->InPrediction() )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD_ENT( GetOwner() );
		// Let the viewmodel shake at about 10% of the amplitude of the player's view
		GetViewEffects()->ApplyShake( vmorigin, vmangles, 0.1 );	

		// Publish the render snapshot once, outside prediction. Bone jobs never
		// read the input state or advance the animation clock.
		const auto next = weapon_pose::Update( this, owner );
		AUTO_LOCK_FM( m_BoneSetupLock );
		if ( next != m_visualPose )
			InvalidateBoneCache();
		m_visualPose = next;
	}

	SetLocalOrigin( vmorigin );
	SetLocalAngles( vmangles );
#endif
}


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
CStudioHdr *CTerrorViewModel::OnNewModel( void )
{
	weapon_pose::Reset( this );
	m_visualPose = {};
	m_keepOriginalCamera = false;
	CStudioHdr *hdr = BaseClass::OnNewModel();
	LookupPoseParameters( hdr );
	// The studio table is zero-based. Use this model even for weapons
	// which redirect the public attachment lookup to another entity.
	m_inspectAttachment = C_BaseAnimating::LookupAttachment( "l4n_inspect" ) - 1;
	m_cameraAttachment = C_BaseAnimating::LookupAttachment( "attach_camera" ) - 1;

	m_iMuzzleFlashAttachment = LookupAttachment( "muzzle_flash" );
	m_iMuzzleFlashAttachment_Right = LookupAttachment( "muzzle_flash_r" );
	m_iMuzzleFlashAttachment_Left = LookupAttachment( "muzzle_flash_l" );
	m_iEjectBrassAttachment_Normal = LookupAttachment( "shell" );
	m_iEjectBrassAttachment_Right = LookupAttachment( "shell_r" );
	m_iEjectBrassAttachment_Left = LookupAttachment( "shell_l" );

	return hdr;
}

// Resolve an attachment from the native pose without calling GetAttachment
// (which would recursively enter SetupBones). Include parent rotations.
static bool OriginalAttachment( CStudioHdr *hdr, int index, const Vector pos[], const Quaternion q[],
	int mask, matrix3x4_t &local )
{
	if ( index < 0 || index >= hdr->GetNumAttachments() )
		return false;
	local = hdr->pAttachment( index ).local;
	int bone = hdr->GetAttachmentBone( index );
	if ( bone < 0 )
		return false;
	while ( bone >= 0 )
	{
		if ( bone >= hdr->numbones() || !( hdr->boneFlags( bone ) & mask ) )
			return false;
		matrix3x4_t parent, result;
		QuaternionMatrix( q[bone], pos[bone], parent );
		ConcatTransforms( parent, local, result );
		local = result;
		const int next = hdr->boneParent( bone );
		if ( next >= bone )
			return false;
		bone = next;
	}
	return true;
}

// The outer envelope raises and lowers the weapon. Between those ramps,
// pause on the receiver, roll to see the top, then pause before returning.
static void InspectTurn( CStudioHdr *hdr, int mask, int attachment, int type, float phase, float turn,
	Vector pos[], Quaternion q[] )
{
	const bool pistol = type == WEAPONTYPE_PISTOL;
	const bool compact = type == WEAPONTYPE_SUBMACHINEGUN;
	const bool heavy = type == WEAPONTYPE_SHOTGUN || type == WEAPONTYPE_MACHINEGUN ||
		type == WEAPONTYPE_SNIPER_RIFLE || type == WEAPONTYPE_GRENADE_LAUNCHER;
	const float arc = pistol ? 1.25f : compact ? 1.1f : heavy ? .75f : 1.f;
	Vector pivot( pistol ? 11.f : compact ? 13.f : 15.f, -4, -4 );
	matrix3x4_t local;
	if ( OriginalAttachment( hdr, attachment, pos, q, mask, local ) )
	{
		Vector candidate;
		MatrixPosition( local, candidate );
		if ( candidate.IsValid() && candidate.LengthSqr() < 64.f * 64.f )
			pivot = candidate;
	}

	const float sweep = SimpleSplineRemapValClamped( phase, .34f, .66f, 0.f, 1.f );
	const float t = clamp( turn, 0.f, 1.f );
	const QAngle angle( -7 + 5*sweep, 24 - 12*sweep, -20 + 34*sweep );
	Quaternion rotation;
	AngleQuaternion( angle * (t * arc), rotation );
	const Vector lift = Vector( pistol ? -.5f : -1.5f, 2.f - .5f*sweep, 1.5f + .5f*sweep ) * t;
	for ( int i = 0; i < hdr->numbones(); ++i )
	{
		if ( hdr->boneParent( i ) >= 0 || !( hdr->boneFlags( i ) & mask ) )
			continue;
		Vector offset;
		VectorRotate( pos[i] - pivot, rotation, offset );
		pos[i] = pivot + lift + offset;
		Quaternion original = q[i];
		QuaternionMult( rotation, original, q[i] );
	}
}

void CTerrorViewModel::StandardBlendingRules( CStudioHdr *hdr, const matrix3x4_t &root, Vector pos[],
	QuaternionAligned q[], float time, int mask )
{
	const auto &pose = m_visualPose;
	const bool blend = pose.transition < 1 && ( pose.previousSeq >= 0 || pose.previousTurn > 0 );
	if ( ( pose.turn > 0 || ( blend && pose.previousTurn > 0 ) ) && m_inspectAttachment >= 0 )
		mask |= BONE_USED_BY_ATTACHMENT;
	BaseClass::StandardBlendingRules( hdr, root, pos, q, time, mask );
	m_keepOriginalCamera = false;
	if ( ( pose.weight <= 0 && pose.turn <= 0 && !blend ) || !hdr ||
		!hdr->SequencesAvailable() || hdr->numbones() > MAXSTUDIOBONES )
		return;

	// DrawModel feeds attach_camera back into ModifyPlayerView. Preserve
	// its native transform even while an authored clip rotates the gun.
	matrix3x4_t local;
	if ( ( mask & BONE_USED_BY_ATTACHMENT ) && m_cameraAttachment >= 0 &&
		m_cameraAttachment < hdr->GetNumAttachments() &&
		!( hdr->pAttachment( m_cameraAttachment ).flags & ATTACHMENT_FLAG_WORLD_ALIGN ) )
	{
		if ( !OriginalAttachment( hdr, m_cameraAttachment, pos, q, mask, local ) )
			return;
		ConcatTransforms( root, local, m_originalCamera );
		ApplyBoneMatrixTransform( m_originalCamera );
		m_keepOriginalCamera = true;
	}

	float parameters[MAXSTUDIOPOSEPARAM];
	GetPoseParameters( hdr, parameters );
	const float t = clamp( pose.transition, 0.f, 1.f );
	const auto ik = weapon_pose::BlendIk( pose.previousWeight, pose.weight, t );
	auto sample = [&]( Vector *p, Quaternion *rot, int seq, int layer, int base, float cycle,
		float weight, float turn, float phase, float ikWeight )
	{
		if ( turn > 0 )
			return InspectTurn( hdr, mask, m_inspectAttachment, pose.weaponType, phase, turn, p, rot );
		// A paired layer replaces its source sequence. Bone sampling does
		// not dispatch clip events or write predicted animation state.
		if ( layer >= 0 )
			seq = layer;
		if ( weight <= 0 || seq < 0 || seq >= hdr->GetNumSeq() )
			return;
		weight = clamp( weight, 0.f, 1.f );
		auto accumulate = [&]( int index, float phaseCycle )
		{
			phaseCycle = clamp( phaseCycle, 0.f, 1.f );
			// Register hand targets before SetupBones solves the native IK
			// context. During a crossfade the two bone samples are independent,
			// but the IK dependencies share one ordered list.
			AccumulatePose( hdr, blend ? nullptr : m_pIk, p, rot, index, phaseCycle, parameters, mask, weight, time );
			if ( blend && m_pIk && ikWeight > 0 )
				m_pIk->AddDependencies( hdr->pSeqdesc( index ), index, phaseCycle, parameters, ikWeight );
		};
		// Authored recoil deltas sit on the continuously running ADS idle.
		if ( ( hdr->pSeqdesc( seq ).flags & STUDIO_DELTA ) && base >= 0 && base < hdr->GetNumSeq() )
			accumulate( base, pose.baseCycle );
		accumulate( seq, cycle );
	};
	auto current = [&] {
		sample( pos, q, pose.seq, pose.layer, pose.base, pose.cycle, pose.weight, pose.turn, pose.inspectTime, ik.current );
	};
	if ( !blend )
		return current();

	// Evaluate both samples from the same native bones. Accumulating one
	// over the other would double recoil if a burst restarts a delta clip.
	Vector oldPos[MAXSTUDIOBONES];
	QuaternionAligned oldQ[MAXSTUDIOBONES];
	for ( int i = 0; i < hdr->numbones(); ++i )
	{
		if ( !( hdr->boneFlags( i ) & mask ) )
			continue;
		oldPos[i] = pos[i];
		oldQ[i] = q[i];
	}
	sample( oldPos, oldQ, pose.previousSeq, pose.previousLayer, pose.previousBase,
		pose.previousCycle, pose.previousWeight, pose.previousTurn, pose.previousInspectTime, ik.previous );
	current();
	for ( int i = 0; i < hdr->numbones(); ++i )
	{
		if ( !( hdr->boneFlags( i ) & mask ) )
			continue;
		pos[i] = oldPos[i] + (pos[i] - oldPos[i]) * t;
		QuaternionBlend( oldQ[i], q[i], t, q[i] );
	}
}

void CTerrorViewModel::FormatViewModelAttachment( int index, matrix3x4_t &world )
{
	if ( m_keepOriginalCamera && index == m_cameraAttachment )
		world = m_originalCamera;
	BaseClass::FormatViewModelAttachment( index, world );
}

//--------------------------------------------------------------------------------------------------------
int CTerrorViewModel::GetMuzzleAttachment( bool bDualWielding, bool bFiringRightSide )
{
	if ( bDualWielding )
	{
		if ( bFiringRightSide )
		{
			return m_iMuzzleFlashAttachment_Right;
		}
		else
		{
			return m_iMuzzleFlashAttachment_Left;	
		}
	}

	return m_iMuzzleFlashAttachment;
}


//--------------------------------------------------------------------------------------------------------
int CTerrorViewModel::GetShellAttachment( bool bDualWielding, bool bFiringRightSide )
{
	if ( bDualWielding )
	{
		if ( bFiringRightSide )
		{
			return m_iEjectBrassAttachment_Right;
		}
		else
		{
			return m_iEjectBrassAttachment_Left;	
		}
	}

	return m_iEjectBrassAttachment_Normal;
}

#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CTerrorViewModel::LookupPoseParameters( CStudioHdr *hdr )
{
	m_moveXPoseParam = LookupPoseParameter( hdr, "move_x" );
	m_verticalAimPoseParam = LookupPoseParameter( hdr, "ver_aims" );
	m_horizAimPoseParam = LookupPoseParameter( hdr, "hor_aims" );
	m_previousYaw = GetLocalAngles()[YAW];

	// Set the body_pitch pose param based on our eye pitch
	int bodyPitchPoseParam = LookupPoseParameter( hdr, "body_pitch" );
	if ( bodyPitchPoseParam >= 0 )
	{
		SetPoseParameter( bodyPitchPoseParam, 0.0f );
	}

	// Set the body_pitch pose param based on our eye pitch
	int bodyYawPoseParam = LookupPoseParameter( hdr, "body_yaw" );
	if ( bodyYawPoseParam >= 0 )
	{
		SetPoseParameter( bodyYawPoseParam, 0.0f );
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
#ifdef CLIENT_DLL
void CTerrorViewModel::UpdateFidget( C_BasePlayer *player )
{
	// Need a 2nd overlay for fidgets
	if ( GetNumAnimOverlays() < VIEWMODEL_NUM_LAYERS )
		return;

	C_AnimationLayer *mainLayer = GetAnimOverlay( VIEWMODEL_FIRE_LAYER );
	if ( mainLayer->GetWeight() > 0 )
	{
		m_fidgetTimer.Invalidate();
		return;
	}

	C_AnimationLayer *fidgetLayer = GetAnimOverlay( VIEWMODEL_FIDGET_LAYER );
	if ( fidgetLayer->GetOrder() != C_BaseAnimatingOverlay::MAX_OVERLAYS )
	{
		m_fidgetTimer.Invalidate();
		return;
	}

	if ( !m_fidgetTimer.HasStarted() )
	{
		const float minFidgetTime = 1.0f;
		const float maxFidgetTime = 3.0f;
		m_fidgetTimer.Start( RandomFloat( minFidgetTime, maxFidgetTime ) );
		return;
	}

	if ( m_fidgetTimer.IsElapsed() )
	{
		// start a new fidget layer
		m_fidgetTimer.Invalidate();

		CTerrorWeapon *weapon = GetOwningTerrorWeapon();
		if ( !weapon )
			return;

		int nSequence = SelectWeightedSequence( weapon->TranslateViewmodelActivity( ACT_VM_FIDGET_LAYER ) );
		fidgetLayer->SetSequence( nSequence );
		if ( nSequence < 0 )
		{
			fidgetLayer->SetSequence( 0 );
			fidgetLayer->SetOrder( C_BaseAnimatingOverlay::MAX_OVERLAYS );
			fidgetLayer->SetWeight( 0.0f );
			return; // no fidgets for this viewmodel
		}

		fidgetLayer->SetWeight( 1.0f );
		fidgetLayer->SetOrder( 1 );
		fidgetLayer->SetPrevCycle( 0.0f );
		fidgetLayer->SetCycle( 0.0f );
		fidgetLayer->m_flLayerAnimtime = gpGlobals->curtime;
	}
}
#endif


//--------------------------------------------------------------------------------------------------------
// set some pose parameters for movement and aim
#ifdef CLIENT_DLL
void CTerrorViewModel::CalcPoseParameters( C_BasePlayer *player )
{
	CStudioHdr *hdr = GetModelPtr();
	if ( !hdr )
		return;

	C_TerrorPlayer *terrorPlayer = C_TerrorPlayer::GetLocalOrInEyeTerrorPlayer();
	if ( !terrorPlayer )
		return;

	C_TerrorPlayer *owner = ToTerrorPlayer( GetOwner() );
	if ( !owner )
		return;

	C_TerrorPlayer *localPlayer = C_TerrorPlayer::GetLocalTerrorPlayer();
	if ( !localPlayer )
		return;

	if ( !r_drawviewmodel.GetBool() )
		return;

	static const int WeaponBodyGroup = 0;
	SetBodygroup( WeaponBodyGroup, 0 );

	static const int ArmBodyGroup = 1;
	SetBodygroup( ArmBodyGroup, owner->GetCharacter() );

	float deltaT = gpGlobals->frametime;

	// Set the move_x pose parameter
	if ( m_moveXPoseParam >= 0 )
	{
		Vector vel;
		vel = localPlayer->GetLocalVelocity();
		vel.z = 0.0f;
		float speed = vel.Length2D();
		Vector forward;
		QAngle eyeAngles = terrorPlayer->EyeAngles();
		eyeAngles[PITCH] = 0.0f;
		eyeAngles[ROLL] = 0.0f;
		AngleVectors( eyeAngles, &forward );
		vel.NormalizeInPlace();
		forward.NormalizeInPlace();
		bool backingUp = false;
		if ( vel.Dot( forward ) < -0.1f )
		{
			backingUp = true;
		}

		float runSpeed = owner->GetRunTopSpeed();
		float walkSpeed = owner->GetWalkTopSpeed();

		float minVal, maxVal, val;
		GetPoseParameterRange( m_moveXPoseParam, minVal, maxVal );

		float standVal = minVal + (maxVal - minVal) * 0.5f;
		float walkVal = standVal + (maxVal - standVal) * 0.5f;

		float standFrac = 0.75f;	// slower than this uses the stand speed
		if ( walkSpeed == runSpeed )
		{
			if ( speed < walkSpeed * standFrac )
			{
				val = standVal;
			}
			else
			{
				val = standVal + speed/walkSpeed*(maxVal-standVal)*0.5f;
			}
		}
		else
		{
			if ( speed < walkSpeed * standFrac )
			{
				val = standVal;
			}
			else if ( speed < walkSpeed )
			{
				val = standVal + speed/walkSpeed*(maxVal-standVal)*0.5f;
			}
			else
			{
				val = walkVal + (speed-walkSpeed)/(runSpeed-walkSpeed)*(maxVal-walkVal);
			}
		}

		if ( backingUp )
		{
			val = -val;
		}

		// smoothly interpolate to the target
		float currentFraction = GetPoseParameter( m_moveXPoseParam );
		float currentVal = minVal + currentFraction * ( maxVal - minVal );

		float scale = 1.0f;
		if ( fabs( currentVal ) > fabs( val ) )
		{
			scale = 2.0f;
		}

		if ( currentVal < val )
		{
			currentVal += deltaT*scale;
			currentVal = clamp( currentVal, currentVal, val );
			currentVal = MIN( currentVal, val );
		}
		else if ( currentVal > val )
		{
			currentVal -= deltaT*scale;
			currentVal = MAX( currentVal, val );
		}

		SetPoseParameter( hdr, m_moveXPoseParam, currentVal );
	}

	// Set the ver_aims pose param based on our eye pitch
	if ( m_verticalAimPoseParam >= 0 )
	{
		float minVal, maxVal, val;
		GetPoseParameterRange( m_verticalAimPoseParam, minVal, maxVal );
		float standingPitch = AngleNormalize( terrorPlayer->EyeAngles()[ PITCH ] );
		float crouchedPitch = -fabs( standingPitch );

		float viewHeightPercent = (owner->GetViewOffset().z - VEC_DUCK_VIEW.z) / (VEC_VIEW.z - VEC_DUCK_VIEW.z);

		CTerrorWeapon *pWeapon = GetOwningTerrorWeapon();
		if ( pWeapon && pWeapon->GetWeaponID() == WEAPON_MOLOTOV )
		{
			viewHeightPercent = 1.0f;
		}

		float pitch = standingPitch * viewHeightPercent + crouchedPitch * ( 1.0f - viewHeightPercent );

		float scaledPitch = (pitch + 90.0f) / 180.0f;
		val = minVal + scaledPitch * (maxVal - minVal);

		// smoothly interpolate to the target
		float currentFraction = GetPoseParameter( m_verticalAimPoseParam );
		float currentVal = minVal + currentFraction * ( maxVal - minVal );

		if ( currentVal < val )
		{
			currentVal += deltaT*10.0f;
			currentVal = MIN( currentVal, val );
		}
		else if ( currentVal > val )
		{
			currentVal -= deltaT*10.0f;
			currentVal = MAX( currentVal, val );
		}

		SetPoseParameter( hdr, m_verticalAimPoseParam, currentVal );
	}

	// Set the hor_aims pose param based on our eye pitch
	if ( m_horizAimPoseParam >= 0 )
	{
		float currentYaw = terrorPlayer->EyeAngles()[YAW];

		const float magnitude = 90.0f;
		float yawDelta = AngleNormalize(currentYaw - m_previousYaw) / magnitude;

		float newYaw = m_previousYaw + 0.15f * yawDelta * magnitude;
		if ( m_previousYaw < currentYaw )
		{
			newYaw = MAX( newYaw, currentYaw );
		}
		else if ( m_previousYaw > currentYaw )
		{
			newYaw = MIN( newYaw, currentYaw );
		}
		m_previousYaw = AngleNormalize( newYaw );
		SetPoseParameter( hdr, m_horizAimPoseParam, yawDelta );
	}
	OnLatchInterpolatedVariables( LATCH_ANIMATION_VAR );

	if ( !localPlayer->IsAlive() )
	{
		ResetPoseParameterInterpolation();
	}
}


//--------------------------------------------------------------------------------------------------------  
bool C_ViewmodelAttachmentModel::InitializeAsClientEntity( const char *pszModelName, bool bRenderWithViewModels )
{
	if ( !BaseClass::InitializeAsClientEntity( pszModelName, bRenderWithViewModels ) )
		return false;

	AddEffects( EF_BONEMERGE );
	AddEffects( EF_BONEMERGE_FASTCULL );
	AddEffects( EF_NODRAW );
	return true;
}

void C_ViewmodelAttachmentModel::SetViewmodel( C_TerrorViewModel *pVM )
{
	m_hViewmodel = pVM;
}

void C_ViewmodelAttachmentModel::GetToolRecordingState( KeyValues *msg )
{
	if ( !ToolsEnabled() )
		return;

	BaseClass::GetToolRecordingState( msg );

	msg->SetInt( "viewmodel", 1 );

	static HKeySymbol baseEntitySym = KeyValuesSystem()->GetSymbolForString( "baseentity" );
	BaseEntityRecordingState_t *pBaseEntity = (BaseEntityRecordingState_t*)msg->GetPtr( baseEntitySym );
	if ( C_TerrorPlayer *pPlayer = C_TerrorPlayer::GetLocalOrInEyeTerrorPlayer() )
	{
		if ( C_BaseViewModel *pViewModel = pPlayer->GetViewModel() )
		{
			pBaseEntity->m_nOwner = pViewModel->entindex();
			pBaseEntity->m_bVisible = pViewModel->IsVisible();
		}
		else
		{
			pBaseEntity->m_nOwner = pPlayer->entindex();
		}
	}
}

int C_ViewmodelAttachmentModel::InternalDrawModel( int flags, const RenderableInstance_t &instance )
{
	CMatRenderContextPtr pRenderContext( materials );

	C_BaseViewModel *pViewmodel = m_hViewmodel;

	if ( pViewmodel && pViewmodel->ShouldFlipViewModel() )
		pRenderContext->CullMode( MATERIAL_CULLMODE_CW );

	int ret = BaseClass::InternalDrawModel( flags, instance );

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );

	return ret;
}



//--------------------------------------------------------------------------------------------------------
void C_TerrorViewModel::OnSetDormant( bool bDormant )
{
	if ( bDormant )
	{
		RemoveViewmodelAddon();
	}
}

//--------------------------------------------------------------------------------------------------------
void C_TerrorViewModel::OnDataChanged( DataUpdateType_t updateType )
{
	// TODO: only update viewmodel addon here
	BaseClass::OnDataChanged( updateType );
}


//--------------------------------------------------------------------------------------------------------
void C_TerrorViewModel::UpdateViewmodelAddon( void )
{
	C_TerrorPlayer *owner = ToTerrorPlayer( GetOwner() );
	if ( !owner || owner->GetTeamNumber() != TEAM_SURVIVOR )
	{
		RemoveViewmodelAddon();
		return;
	}

	CTerrorWeapon *weapon = GetOwningTerrorWeapon();
	if ( !weapon )
	{
		RemoveViewmodelAddon();
		return;
	}

	const CTerrorWeaponInfo &weaponInfo = weapon->GetTerrorWeaponData();
	const char *addonName = weaponInfo.GetViewModelAddonName( SurvivorCharacterName( owner->GetCharacter() ), weapon->IsDualWielding() );
	if ( !addonName || !*addonName )
	{
		RemoveViewmodelAddon();
		return;
	}

	C_ViewmodelAttachmentModel *pEnt = m_viewmodelAddon.Get();

	if ( pEnt && FStrEq( m_viewmodelAddonName, addonName ) )
	{
		return;	// already have the correct addon
	}

	RemoveViewmodelAddon();

	pEnt = new class C_ViewmodelAttachmentModel;
	if ( !pEnt )
		return;

	if ( pEnt->InitializeAsClientEntity( addonName, true ) == false )
		return;

	m_viewmodelAddon = pEnt;
	V_strncpy( m_viewmodelAddonName, addonName, sizeof( m_viewmodelAddonName ) );
	pEnt->SetSkin( GetSkin() );
	pEnt->SetParent( this );
	pEnt->SetLocalOrigin( vec3_origin );
	pEnt->UpdatePartitionListEntry();
	pEnt->CollisionProp()->MarkPartitionHandleDirty();
	pEnt->UpdateVisibility();
	pEnt->SetViewmodel( this );
}


//--------------------------------------------------------------------------------------------------------
void C_TerrorViewModel::RemoveViewmodelAddon( void )
{
	C_BaseAnimating *pEnt = m_viewmodelAddon.Get();
	if ( pEnt )
	{
		pEnt->Remove();
	}
}


#endif


//--------------------------------------------------------------------------------------------------------
