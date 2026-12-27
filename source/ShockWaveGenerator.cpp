#include "ShockWaveGenerator.h"
#include "Game/LiveActor/ActorCameraInfo.h"
#include "Game/LiveActor/HitSensor.h"
#include "Game/MapObj/MapObjActor.h"
#include "Game/Util.h"
#include "Game/Util/ActionSoundUtil.h"
#include "Game/Util/ActorAnimUtil.h"
#include "Game/Util/ActorCameraUtil.h"
#include "Game/Util/ActorInitUtil.h"
#include "Game/Util/ActorMovementUtil.h"
#include "Game/Util/ActorSensorUtil.h"
#include "Game/Util/ActorSwitchUtil.h"
#include "Game/Util/DemoUtil.h"
#include "Game/Util/EffectUtil.h"
#include "Game/Util/JMapUtil.h"
#include "Game/Util/LiveActorUtil.h"
#include "Game/Util/NerveUtil.h"
#include "Game/Util/ObjUtil.h"
#include "syati.h"

#define GET_NERVE(cls, nerve) (&Nrv##cls::nerve::sInstance)

namespace {
static const char *cDemoCameraName = "衝撃波カメラ";
static const s32 sStepForGenerate = 50;
static const s32 sStepForDemoEcho = 1;
static const f32 sHitCylinderRadius = 400.0f;
static const f32 sEnableCameraStartDistance = 2000.0f;
}; // namespace

namespace NrvShockWaveGenerator {
FULL_NERVE(ShockWaveGeneratorNrvWait, ShockWaveGenerator, Wait);
FULL_NERVE(ShockWaveGeneratorNrvDemoEcho, ShockWaveGenerator, DemoEcho);
FULL_NERVE(ShockWaveGeneratorNrvGenerate, ShockWaveGenerator, Generate);
}; // namespace NrvShockWaveGenerator

ShockWaveGenerator::ShockWaveGenerator(const char *pName)
    : LiveActor(pName), mCameraInfo() {}

void ShockWaveGenerator::init(const JMapInfoIter &rIter) {
  MR::processInitFunction(this, rIter, false);

  mColorFrame = 0;
  MR::getJMapInfoArg7NoInit(rIter, &mColorFrame);

  if (!MR::initActorCamera(this, rIter, &mCameraInfo)) {
    mCameraInfo = nullptr;
  }

  MR::setClippingTypeSphereContainsModelBoundingBox(this, 100.0f);

  initNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvWait), 0);
  makeActorAppeared();
}

void ShockWaveGenerator::exeWait() {
  if (MR::isFirstStep(this)) {
    MR::startBrkAndSetFrameAndStop(this, "SpinHit", 0);
    MR::startBpk(this, "ColorChange");
    MR::setBpkFrameAndStop(this, mColorFrame);
    MR::startBtkAndSetFrameAndStop(this, "SpinHit", 0);
    MR::validateClipping(this);
  }
}

void ShockWaveGenerator::exeDemoEcho() {
  if (MR::isFirstStep(this)) {
    MR::startActorCameraTargetSelf(this, mCameraInfo, 0);
  }

  MR::tryRumblePadVeryWeak(this, 0);

  if (MR::isStep(this, ::sStepForDemoEcho)) {
    MR::endDemo(this, ::cDemoCameraName);
    setNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvGenerate));
  }
}

void ShockWaveGenerator::exeGenerate() {
  if (MR::isFirstStep(this)) {
    MR::tryStartAllAnim(this, "SpinHit");
    sendMsgShockWaveToNearEnemy();

    MR::emitEffect(this, "ShockWave");
  }

  if (MR::isStep(this, ::sStepForGenerate)) {
    if (mCameraInfo != nullptr) {
      MR::endActorCamera(this, 0, mCameraInfo, false);
    }
    setNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvWait));
  }
}

bool ShockWaveGenerator::receiveMsgPlayerAttack(u32 msg, HitSensor *pSender,
                                                HitSensor *pReceiver) {
  bool isActive =
      isNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvGenerate)) ||
      isNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvDemoEcho));

  if (isActive) {
    return false;
  }

  if (MR::isDemoActive()) {
    return false;
  }

  if (pReceiver == getSensor("body") &&
      (MR::isMsgStarPieceAttack(msg) || (msg == 0x74))) {
    startShockWave();
    return true;
  }

  if (pReceiver == getSensor("spin") && MR::isMsgPlayerSpinAttack(msg)) {
    if (isHitCylinder(pSender, pReceiver)) {
      startShockWave();
      return true;
    }
  }

  return false;
}

bool ShockWaveGenerator::isPlayerInCameraStartRange() const {
  return mCameraInfo != nullptr &&
         MR::isNearPlayerAnyTime(this, ::sEnableCameraStartDistance);
}

void ShockWaveGenerator::startShockWave() {

  MR::invalidateClipping(this);

  MR::startActionSound(this, "Generate", mColorFrame, -1, -1);
  if (mCameraInfo != nullptr) {
    if (isPlayerInCameraStartRange()) {
      if (MR::tryStartDemoWithoutCinemaFrame(this, ::cDemoCameraName)) {
        setNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvDemoEcho));
      }
    } else {
      setNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvGenerate));
    }
    return;
  }

  MR::stopSceneForDefaultHit(1);
  setNerve(GET_NERVE(ShockWaveGenerator, ShockWaveGeneratorNrvGenerate));
}

void ShockWaveGenerator::sendMsgShockWaveToNearEnemy() {
  HitSensor *other;
  HitSensor *shockSensor = getSensor("shock");
  for (s32 idx = 0; idx < shockSensor->mNumSensors; idx++) {
    other = shockSensor->mSensors[idx];
    if (MR::isSensorEnemy(other)) {
      MR::sendMsgToEnemyAttackShockWave(other, shockSensor);
    }
  }
}

bool ShockWaveGenerator::isHitCylinder(HitSensor *pSender,
                                       HitSensor *pReceiver) const {
  TVec3f diff;
  diff.sub(pSender->mPosition, pReceiver->mPosition);
  TVec3f up;
  MR::calcUpVec(&up, this);
  TVec3f horiz = MR::vecKillElement(diff, up, &diff);
  return horiz.length() <= pSender->mRadius + 140.0f;
}
