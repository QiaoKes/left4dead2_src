

DLL_IMPORT CLinkedMiniProfiler *g_pPhysicsMiniProfilers;
#if 0
#define BONE_PROFILE(ID)   static CLinkedMiniProfiler s_miniprofiler_##ID(#ID, &g_pPhysicsMiniProfilers);		\
	CMiniProfilerGuard mpguard_##ID(&s_miniprofiler_##ID);
#define BONE_PROFILE_LOOP(ID,COUNT)   static CLinkedMiniProfiler s_miniprofiler_##ID(#ID, &g_pPhysicsMiniProfilers);		\
	CMiniProfilerGuard mpguard_##ID(&s_miniprofiler_##ID,(COUNT));
#define BONE_PROFILE_FUNC()   static CLinkedMiniProfiler s_miniprofiler_FUNC(__FUNCTION__, &g_pPhysicsMiniProfilers);		\
	CMiniProfilerGuard mpguard_##ID(&s_miniprofiler_FUNC);
#else
#define BONE_PROFILE(ID)   
#define BONE_PROFILE_LOOP(ID,COUNT)
#define BONE_PROFILE_FUNC()  
#endif



template <typename T>
class CBoneSetupMemoryPool
{
public:
	T *Alloc()
	{
		T *p = (T *)m_FreeBlocks.Pop();
		if ( !p )
		{
			p = (T *)MemAlloc_AllocAligned( sizeof( T ) * MAXSTUDIOBONES, 16 );
			if ( ((size_t)p) % MAX(TSLIST_NODE_ALIGNMENT,16) != 0 )
				DebuggerBreak();
		}

		return p;
	}

	void Free( T *p )
	{
		m_FreeBlocks.Push( (TSLNodeBase_t *)p );
	}

private:
	CTSListBase m_FreeBlocks;
};

extern CBoneSetupMemoryPool<QuaternionAligned> g_QuaternionPool;
extern CBoneSetupMemoryPool<Vector> g_VectorPool;
extern CBoneSetupMemoryPool<matrix3x4_t> g_MatrixPool;



void CalcDecompressedAnimation( const mstudiocompressedikerror_t *pCompressed, int iFrame, float fraq, Vector &pos, Quaternion &q );
void QuaternionAccumulate( const Quaternion &p, float s, const Quaternion &q, Quaternion &qt );
#include "bone_frame_batch.h"
using PoseChannels = BoneFrame::SequenceChannels<MAXSTUDIOBONES>;
void CalcAnimation( PoseChannels &map, const CStudioHdr *pStudioHdr, Vector *pos, Quaternion *q, mstudioseqdesc_t &seqdesc, int sequence, int animation, float cycle, int boneMask );
void BlendBones( const CStudioHdr *pStudioHdr, QuaternionAligned q1[MAXSTUDIOBONES], Vector pos1[MAXSTUDIOBONES], mstudioseqdesc_t &seqdesc, int sequence, const QuaternionAligned q2[MAXSTUDIOBONES], const Vector pos2[MAXSTUDIOBONES], float s, int boneMask );
void ScaleBones( const CStudioHdr *pStudioHdr, Quaternion q1[MAXSTUDIOBONES], Vector pos1[MAXSTUDIOBONES], int sequence, float s, int boneMask );


