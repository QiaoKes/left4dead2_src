#pragma once
#include "tier0/perf_gpu.h"
#include "tier0/perf_trace.h"
#include "materialsystem/imaterialsystem.h"

namespace
{
using GpuStage = PerfTrace::GpuStage;

// Queue both boundaries without retaining a context across client callbacks.
class GpuScope
{
public:
	explicit GpuScope( GpuStage stage )
	{
		if ( PerfTrace::TimingEnabled() ) Mark( stage );
	}
	~GpuScope()
	{
		if ( PerfTrace::TimingEnabled() ) Mark( GpuStage::Other );
	}
private:
	static void Mark( GpuStage stage )
	{
		CMatRenderContextPtr context( materials );
		context->SetPIXMarker( static_cast<unsigned long>( stage ), PerfTrace::GpuMarker );
	}
};
}
