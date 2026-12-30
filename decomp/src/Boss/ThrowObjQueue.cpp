#include "Boss/ThrowObjQueue.hpp"

#include "MapObj/GeneratorEnemy.hpp"
#include "Math/Vector.hpp"
#include "Types.hpp"

void ThrowObjQueue::throwNext(const sead::Vector3f& trans, const sead::Quatf& quat, const sead::Vector3f& velocity)
{
    S_00125238_0* objs = mObjs;
    if (mNum > 0) {
        s32 first = mFirst;
        s32 capacity = mCapacity;
        if (capacity <= first) first -= capacity;
        objs = &objs[first];
    }
    IThrowObj* obj = objs->unk0;
    obj->startThrow(trans, quat, velocity);
    s32 num = mNum;
    if (num > 0) {
        num--;
        s32 nextFirst = mFirst + 1;
        s32 v4 = mCapacity;
        mFirst = nextFirst;
        if (nextFirst >= v4) mFirst = 0;
        mNum = num;
    }
    s32 capacity2 = mCapacity;
    if (num < capacity2) {
        mNum = num + 1;
        s32 lastIndex = num + mFirst;
        if (lastIndex >= capacity2) lastIndex -= capacity2;
        mObjs[lastIndex].unk0 = obj;
    }
}

void ThrowObjQueue::throwNextFromJoint(const sead::Vector3f& velocity)
{
    S_00125238_0* objs = mObjs;
    if (mNum > 0) {
        s32 first = mFirst;
        s32 capacity = mCapacity;
        if (capacity <= first) first -= capacity;
        objs = &objs[first];
    }
    IThrowObj* iThrowObj = objs->unk0;
    iThrowObj->startThrow(velocity);
    s32 num = mNum;
    if (num > 0) {
        num--;
        s32 nextFirst = mFirst + 1;
        s32 v4 = mCapacity;
        mFirst = nextFirst;
        if (nextFirst >= v4) mFirst = 0;
        mNum = num;
    }
    s32 capacity2 = mCapacity;
    if (num < capacity2) {
        mNum = num + 1;
        s32 lastIndex = num + mFirst;
        if (lastIndex >= capacity2) lastIndex -= capacity2;
        mObjs[lastIndex].unk0 = iThrowObj;
    }
}

void ThrowObjQueue::attachNextToJoint(sead::Matrix34f* jointMtx, sead::Vector3f* offset)
{
    S_00125238_0* objs = mObjs;
    if (mNum > 0) {
        s32 capacity = mCapacity;
        s32 first = mFirst;
        if (capacity <= first) first -= capacity;
        objs = &objs[first];
    }
    IThrowObj* iThrowObj = objs->unk0;
    iThrowObj->hold(jointMtx, offset);
}
