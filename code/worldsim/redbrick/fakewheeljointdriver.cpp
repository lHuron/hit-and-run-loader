#include <worldsim/redbrick/fakewheeljointdriver.h>
#include <worldsim/redbrick/vehicle.h>
#include <worldsim/redbrick/wheel.h>

#include <poser/pose.hpp>
#include <poser/joint.hpp>

FakeWheelJointDriver::FakeWheelJointDriver(
    Vehicle* vehicle, int targetJoint, const rmt::Matrix& restMatrix,
    int copyRotation, const int* copySuspension, int numCopySuspension,
    float steeringMultiplier )
    : mVehicle( vehicle ),
      mTargetJoint( targetJoint ),
      mRestMatrix( restMatrix ),
      mCopyRotation( copyRotation ),
      mNumCopySuspension( 0 ),
      mSteeringMultiplier( steeringMultiplier )
{
    for( int i = 0; i < 4; ++i )
    {
        mCopySuspension[ i ] = -1;
    }
    for( int i = 0;
         copySuspension != NULL && i < numCopySuspension && i < 4; ++i )
    {
        mCopySuspension[ mNumCopySuspension++ ] = copySuspension[ i ];
    }
}

void FakeWheelJointDriver::Update( poser::Pose* pose )
{
    if( mVehicle == NULL || pose == NULL ||
        mTargetJoint < 0 || mTargetJoint >= pose->GetJointCount() )
    {
        return;
    }

    float rotation = 0.0f;
    float steering = 0.0f;
    if( mCopyRotation >= 0 && mCopyRotation < 4 &&
        mVehicle->mWheels[ mCopyRotation ] != NULL )
    {
        Wheel* source = mVehicle->mWheels[ mCopyRotation ];
        rotation = source->mCumulativeRot;
        steering = source->mWheelTurnAngle * mSteeringMultiplier;
    }

    float suspensionOffset = 0.0f;
    if( mNumCopySuspension > 0 )
    {
        int count = 0;
        for( int i = 0; i < mNumCopySuspension; ++i )
        {
            const int wheelIndex = mCopySuspension[ i ];
            if( wheelIndex >= 0 && wheelIndex < 4 &&
                mVehicle->mWheels[ wheelIndex ] != NULL )
            {
                suspensionOffset +=
                    mVehicle->mWheels[ wheelIndex ]->mYOffset;
                ++count;
            }
        }
        if( count > 0 )
        {
            suspensionOffset /= static_cast< float >( count );
        }
    }

    rmt::Matrix matrix = mRestMatrix;
    const rmt::Vector restTranslation( mRestMatrix.m[ 3 ][ 0 ],
                                       mRestMatrix.m[ 3 ][ 1 ],
                                       mRestMatrix.m[ 3 ][ 2 ] );
    matrix.FillRotateXYZ( rotation, steering, 0.0f );
    matrix.m[ 3 ][ 0 ] = restTranslation.x;
    matrix.m[ 3 ][ 1 ] = restTranslation.y + suspensionOffset;
    matrix.m[ 3 ][ 2 ] = restTranslation.z;
    matrix.m[ 3 ][ 3 ] = 1.0f;

    poser::Joint* joint = pose->GetJoint( mTargetJoint );
    joint->SetObjectMatrix( matrix );
}
