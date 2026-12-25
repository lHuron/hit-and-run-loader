#ifndef FAKEWHEELJOINTDRIVER_H
#define FAKEWHEELJOINTDRIVER_H

//=============================================================================
// FakeWheelJointDriver
//
// Drives an extra model joint (for example w4 or s0) from one of the four
// physics wheels configured by CustomCarSupport.ini. CopyRotation copies the
// spin/steer rotation, CopySuspension adds the average suspension offset of
// the listed source wheels and SteeringMultiplier scales the steering angle.
//=============================================================================

#include <poser/pose.hpp>
#include <poser/posedriver.hpp>
#include <radmath/radmath.hpp>

class Vehicle;

class FakeWheelJointDriver : public poser::PoseDriver
{
public:
    FakeWheelJointDriver( Vehicle* vehicle, int targetJoint,
                          const rmt::Matrix& restMatrix,
                          int copyRotation,
                          const int* copySuspension, int numCopySuspension,
                          float steeringMultiplier );

    virtual void Advance( float dt ) {}
    virtual void Update( poser::Pose* pose );

private:
    Vehicle* mVehicle;
    int mTargetJoint;
    rmt::Matrix mRestMatrix;
    int mCopyRotation;
    int mCopySuspension[ 4 ];
    int mNumCopySuspension;
    float mSteeringMultiplier;
};

#endif // FAKEWHEELJOINTDRIVER_H
