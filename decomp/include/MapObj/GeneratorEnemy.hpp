#pragma once

#include "Library/MapObj/MapObjActorTypes.hpp"
#include "Math/Vector.hpp"
#include "Raw.hpp"
#include "System/SafeString.hpp"
#include "Types.hpp"

class GeneratorEnemy;
class GeneratorEnemyNrvWait;
class GoAndReturnPartsNrvStandBy;
class IThrowObj;
struct S_00308320_0;
struct S_C_003C8EC4_60;
struct S_C_003C8EC4_64;
struct S_C_003C8EC4_64_0;
namespace al { class ActorInitInfo; }
namespace al { class BreakModel; }
namespace al { class HitSensor; }

// 0x4 bytes, as far as is known
struct S_C_003C8EC4_60
{
    IThrowObj* unk0; // 0
};

// 0x1c bytes, as far as is known
struct S_00308320_0
{
    u8 unk0[0x4];
    s32 unk4; // 4
    u8 unk8[0x10];
    s32 unk18; // 18
};

// 0x4 bytes, as far as is known
struct S_C_003C8EC4_64
{
    S_C_003C8EC4_64_0* unk0; // 0
};

// 0x8 bytes, as far as is known
struct S_C_003C8EC4_64_0
{
    u8 unk0[0x4];
    s32 unk4; // 4
};

// What a queue of thrown things needs to know: whether the thing is free, and how to throw it.
// 0x4 bytes, as far as is known
class IThrowObj
{
public:
    virtual bool isEnableThrow() = 0; // v00
    virtual void startThrow(const sead::Vector3f& trans, const sead::Quatf& quat, const sead::Vector3f& velocity) = 0; // v04
    virtual void hold(sead::Matrix34f* holdMtx, sead::Vector3f* holdOffset) {} // v08
    virtual void startThrow(const sead::Vector3f& velocity) {} // v0C

};

// A machine that lets out Goombas or Dry Bones as long as stage switch A is on; an invincible player breaks it for three coins.
// 0x6c bytes
class GeneratorEnemy : public al::MapObjActor
{
public:
    GeneratorEnemy(const sead::SafeString& name); // 0014CB1C
    virtual void init(const al::ActorInitInfo& info); // 0014C808 v04
    virtual bool receiveMsg(u32 msg, al::HitSensor* other, al::HitSensor* self); // 0014C76C v34
    void exeRelease(); // 0014C5FC

    IThrowObj** mEnemies; // 60
    al::BreakModel* mBreakModel; // 64
    s32 mEnemyNum; // 68
};

extern GeneratorEnemyNrvWait sGeneratorEnemyNrvWait;
extern GoAndReturnPartsNrvStandBy sGoAndReturnPartsNrvStandBy;
