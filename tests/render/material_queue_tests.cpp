#include <gtest/gtest.h>
#include "../../src/materialsystem/imaterialsysteminternal.h"

namespace
{
struct Recorder
{
    CMatCallQueue queue;
    int expected = 0;
    void Visit( int value )
    {
        EXPECT_EQ( expected++, value );
        if ( value == 63 ) queue.QueueCall( this, &Recorder::Visit, 64 );
    }
};

TEST( MaterialQueue, AppendAcrossPageAndFlushWithoutCalling )
{
    Recorder recorder;
    for ( int i = 0; i < 64; ++i ) recorder.queue.QueueCall( &recorder, &Recorder::Visit, i );
    EXPECT_EQ( recorder.queue.Count(), 64 );
    recorder.queue.CallQueued();
    EXPECT_EQ( recorder.expected, 65 );
    EXPECT_EQ( recorder.queue.Count(), 0 );
    for ( int i = 0; i < 200; ++i ) recorder.queue.QueueCall( &recorder, &Recorder::Visit, i );
    recorder.queue.Flush();
    EXPECT_EQ( recorder.queue.Count(), 0 );
    recorder.queue.QueueCall( &recorder, &Recorder::Visit, 65 );
    recorder.queue.CallQueued();
    EXPECT_EQ( recorder.expected, 66 );
}
}
