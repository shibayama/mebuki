#include <Arduino.h>
#include <AccelStepper.h>

// =====================================================
// Hardware
// =====================================================
// ===== Motor (28BYJ-48 + ULN2003) =====
constexpr int IN1 = 25, IN2 = 26, IN3 = 27, IN4 = 33;
AccelStepper stepper(AccelStepper::HALF4WIRE, IN1, IN3, IN2, IN4);

// ===== Hall sensor =====
constexpr int PIN_HALL = 32;
constexpr bool HALL_ACTIVE_LOW = true;

// ===== Mist output (use former pump pin) =====
constexpr int PIN_MIST = 23;
// ★指定：true（Active-High）
constexpr bool MIST_ACTIVE_HIGH = true;

// =====================================================
// Mechanics
// =====================================================
constexpr long STEPS_PER_REV = 4096; // 28BYJ-48 HALF step 目安
constexpr long POS_0_STEPS = 0;
constexpr long POS_180_STEPS = STEPS_PER_REV / 2; // 180°は半回転（constexpr安全）

inline long degToStepsRound(float deg)
{
  return lroundf((float)STEPS_PER_REV * (deg / 360.0f));
}

// =====================================================
// Motion tuning
// =====================================================
constexpr float ACCEL = 200.0f;
constexpr float SWING_MAX_SPEED = 260.0f;
constexpr float SPIN_MAX_SPEED = 300.0f;
constexpr float MOVE_MAX_SPEED = 280.0f; // 0<->180移動

// =====================================================
// Homing
// =====================================================
constexpr float HOME_SPEED = 400.0f;
constexpr float HOME_ESCAPE_SPEED = 250.0f;
constexpr int HOME_DIR = +1;

constexpr uint32_t HOME_TIMEOUT_MS = 180UL * 1000UL; // 3分
constexpr uint8_t HALL_STABLE_COUNT = 5;

// ★検知後オフセット（ステップ）
constexpr long HALL_DELAY_STEPS = 0;

// =====================================================
// Recipe / Presets
// =====================================================
struct Recipe
{
  // ミスト
  uint32_t mist_on_ms;     // ミストON時間
  uint32_t mist_period_ms; // ミスト間隔（例：6時間）

  // 回転動作（従来どおり）
  float osc_deg;     // 揺動角度（±）
  uint8_t osc_sets;  // 揺動セット回数（+A->0->-A->0 を1セット）
  uint8_t spin_revs; // 1回転回数
  bool spin_return0; // true: 0->+360->0 を1回とする / false: 連続
};

struct Preset
{
  const char *name;
  Recipe r;
};

Preset PRESETS[] = {
    // ブロッコリー（例：1時間に30秒）
    {"Broccoli", {30UL * 1000UL, 1UL * 60UL * 60UL * 1000UL, 90.0f, 2, 2, true}},

    // バジル：3時間に20秒（※ここは必要なら 30UL*1000UL にして）
    {"Basil", {20UL * 1000UL, 3UL * 60UL * 60UL * 1000UL, 60.0f, 2, 1, true}},
};
constexpr uint8_t PRESET_COUNT = sizeof(PRESETS) / sizeof(PRESETS[0]);

// ★0=Broccoli / 1=Basil
constexpr uint8_t ACTIVE_PRESET_ID = 1;

Recipe R;

// =====================================================
// State machine
// =====================================================
enum class Mode : uint8_t
{
  HOMING_ESCAPE,
  HOMING_SEARCH,
  HOMING_DELAY_STEPS,

  // ★ミスト用（必要な時だけ）
  MOVE_TO_MIST_POS, // 0 -> 180
  SUPPLY_MIST,      // 180で停止してミスト
  MOVE_TO_0,        // 180 -> 0 へ戻る

  // 通常動作
  OSC_MOVE,
  SPIN_MOVE,

  ERROR
};

Mode mode = Mode::HOMING_SEARCH;

// ---- timers ----
uint32_t homingStartedMs = 0;
uint32_t supplyStartMs = 0;

// ★ミストスケジュール（回転は止めない）
uint32_t nextMistMs = 0; // 次にミストを「やっていい」時刻
bool mistDue = false;    // 次の原点確定後にミストを1回実行するフラグ

// ---- homing vars ----
uint8_t hallStable = 0;
long hallDelayStartPos = 0;

// ---- osc vars ----
long OSC_A_STEPS = 0;
uint8_t osc_set_done = 0;
uint8_t osc_phase = 0;

// ---- spin vars ----
uint8_t spin_done = 0;
uint8_t spin_phase = 0; // return0時: 0=+360へ, 1=0へ

// =====================================================
// Helpers
// =====================================================
bool hallDetected()
{
  int v = digitalRead(PIN_HALL);
  return HALL_ACTIVE_LOW ? (v == LOW) : (v == HIGH);
}

void mistOn() { digitalWrite(PIN_MIST, MIST_ACTIVE_HIGH ? HIGH : LOW); }
void mistOff() { digitalWrite(PIN_MIST, MIST_ACTIVE_HIGH ? LOW : HIGH); }

void enterError(const char *msg)
{
  mode = Mode::ERROR;
  mistOff();
  stepper.setSpeed(0);
  stepper.disableOutputs();
  Serial.print("[ERROR] ");
  Serial.println(msg);
}

void loadPresetFixed()
{
  static_assert(ACTIVE_PRESET_ID < PRESET_COUNT, "ACTIVE_PRESET_ID out of range");
  R = PRESETS[ACTIVE_PRESET_ID].r;
  OSC_A_STEPS = labs(degToStepsRound(R.osc_deg));

  Serial.print("[PRESET] id=");
  Serial.print(ACTIVE_PRESET_ID);
  Serial.print(" name=");
  Serial.println(PRESETS[ACTIVE_PRESET_ID].name);
  Serial.print("  mist_on_ms=");
  Serial.println(R.mist_on_ms);
  Serial.print("  mist_period_ms=");
  Serial.println(R.mist_period_ms);
  Serial.print("  osc_deg=");
  Serial.println(R.osc_deg);
  Serial.print("  osc_sets=");
  Serial.println(R.osc_sets);
  Serial.print("  spin_revs=");
  Serial.println(R.spin_revs);
  Serial.print("  spin_return0=");
  Serial.println(R.spin_return0 ? "true" : "false");
}

// =====================================================
// Homing
// =====================================================
void enterHomingSearch()
{
  mode = Mode::HOMING_SEARCH;
  hallStable = 0;
  stepper.setSpeed((HOME_DIR >= 0) ? +HOME_SPEED : -HOME_SPEED);
  Serial.println("[HOMING] SEARCH");
}

void enterHoming()
{
  // ホーミング中は絶対ミストしない
  mistOff();

  homingStartedMs = millis();
  hallStable = 0;

  stepper.enableOutputs();
  stepper.setMaxSpeed(HOME_SPEED);
  stepper.setAcceleration(ACCEL);

  if (hallDetected())
  {
    mode = Mode::HOMING_ESCAPE;
    stepper.setSpeed((HOME_DIR >= 0) ? -HOME_ESCAPE_SPEED : +HOME_ESCAPE_SPEED);
    Serial.println("[HOMING] hall ON -> ESCAPE until OFF");
  }
  else
  {
    enterHomingSearch();
  }
}

void enterHomingDelaySteps()
{
  mode = Mode::HOMING_DELAY_STEPS;
  hallDelayStartPos = stepper.currentPosition();
  Serial.println("[HOMING] detected -> DELAY");
}

void finishHomeNow()
{
  mistOff(); // 原点確定時もミストしない
  stepper.setSpeed(0);
  stepper.runSpeed();
  stepper.setCurrentPosition(POS_0_STEPS);
  Serial.println("[HOMING] origin=0");
}

// =====================================================
// Mist sequence (only when mistDue==true)
// =====================================================
void enterMoveToMistPos()
{
  mode = Mode::MOVE_TO_MIST_POS;

  // 回転中はミストしない
  mistOff();

  stepper.enableOutputs();
  stepper.setMaxSpeed(MOVE_MAX_SPEED);
  stepper.setAcceleration(ACCEL);
  stepper.moveTo(POS_180_STEPS);

  Serial.println("[STATE] MOVE_TO_MIST_POS (0->180)");
}

void enterSupplyMist()
{
  mode = Mode::SUPPLY_MIST;
  supplyStartMs = millis();

  // ★ミスト中だけ回転停止（脱力）
  stepper.stop();
  stepper.disableOutputs();

  mistOn();
  Serial.print("[STATE] MIST ON ms=");
  Serial.println(R.mist_on_ms);
}

void enterMoveTo0_afterMist()
{
  mode = Mode::MOVE_TO_0;

  // 回転に戻る前に必ずOFF
  mistOff();

  stepper.enableOutputs();
  stepper.setMaxSpeed(MOVE_MAX_SPEED);
  stepper.setAcceleration(ACCEL);
  stepper.moveTo(POS_0_STEPS);

  Serial.println("[STATE] MOVE_TO_0 (180->0)");
}

// =====================================================
// Normal motion: OSC
// =====================================================
void enterOsc()
{
  mode = Mode::OSC_MOVE;

  stepper.enableOutputs();
  stepper.setMaxSpeed(SWING_MAX_SPEED);
  stepper.setAcceleration(ACCEL);

  stepper.moveTo(0);

  osc_set_done = 0;
  osc_phase = 0;

  Serial.print("[STATE] OSC sets=");
  Serial.print(R.osc_sets);
  Serial.print(" Asteps=");
  Serial.println(OSC_A_STEPS);
}

void startNextOscLeg()
{
  long target = 0;
  switch (osc_phase)
  {
  case 0:
    target = +OSC_A_STEPS;
    break; // 0 -> +A
  case 1:
    target = 0;
    break; // +A -> 0
  case 2:
    target = -OSC_A_STEPS;
    break; // 0 -> -A
  case 3:
    target = 0;
    break; // -A -> 0
  default:
    osc_phase = 0;
    target = +OSC_A_STEPS;
    break;
  }
  stepper.moveTo(target);
}

void oscTick()
{
  stepper.run();
  if (stepper.distanceToGo() != 0)
    return;

  // enterOsc直後の「原点へ移動」が終わったら第1レッグ開始
  if (osc_set_done == 0 && osc_phase == 0 && stepper.currentPosition() == 0)
  {
    startNextOscLeg();
    return;
  }

  if (osc_phase == 3)
  {
    osc_set_done++;
    Serial.print("[OSC] set_done=");
    Serial.println(osc_set_done);

    if (osc_set_done >= R.osc_sets)
    {
      // 次：スピンへ
      mode = Mode::SPIN_MOVE;

      stepper.enableOutputs();
      stepper.setMaxSpeed(SPIN_MAX_SPEED);
      stepper.setAcceleration(ACCEL);

      stepper.moveTo(0); // 念のため原点へ
      spin_done = 0;
      spin_phase = 0;

      Serial.print("[STATE] SPIN revs=");
      Serial.print(R.spin_revs);
      Serial.print(" return0=");
      Serial.println(R.spin_return0 ? "true" : "false");
      return;
    }

    osc_phase = 0;
    startNextOscLeg();
    return;
  }

  osc_phase++;
  startNextOscLeg();
}

// =====================================================
// Normal motion: SPIN
// =====================================================
void startNextSpinLeg()
{
  if (R.spin_revs == 0)
  {
    // スピン無しなら次サイクルへ
    enterHoming();
    return;
  }

  if (R.spin_return0)
  {
    if (spin_phase == 0)
    {
      stepper.moveTo(stepper.currentPosition() + STEPS_PER_REV); // +360へ
    }
    else
    {
      stepper.moveTo(0); // 0へ戻る
    }
  }
  else
  {
    // 連続回転（ケーブル注意）
    stepper.moveTo(stepper.currentPosition() + STEPS_PER_REV);
  }
}

void spinTick()
{
  stepper.run();
  if (stepper.distanceToGo() != 0)
    return;

  // 原点に到達したら回し始める
  if (spin_done == 0 && spin_phase == 0 && stepper.currentPosition() == 0)
  {
    startNextSpinLeg();
    return;
  }

  if (R.spin_return0)
  {
    if (spin_phase == 0)
    {
      // +360到達 -> 戻りへ
      spin_phase = 1;
      startNextSpinLeg();
      return;
    }
    else
    {
      // 0へ戻った -> 1回完了
      spin_phase = 0;
      spin_done++;
      Serial.print("[SPIN] done=");
      Serial.println(spin_done);

      if (spin_done >= R.spin_revs)
      {
        // 次サイクル（ホーミングへ）
        enterHoming();
        return;
      }
      startNextSpinLeg();
      return;
    }
  }
  else
  {
    // 連続回転：到達ごとにカウント
    spin_done++;
    Serial.print("[SPIN] done=");
    Serial.println(spin_done);

    if (spin_done >= R.spin_revs)
    {
      // 終了したらホーミングへ
      enterHoming();
      return;
    }
    startNextSpinLeg();
  }
}

// =====================================================
// Setup / Loop
// =====================================================
void setup()
{
  Serial.begin(115200);

  // ★起動グリッチ対策：pinModeより先にOFFレベルを出す
  digitalWrite(PIN_MIST, MIST_ACTIVE_HIGH ? LOW : HIGH); // OFF
  pinMode(PIN_MIST, OUTPUT);
  mistOff();

  pinMode(PIN_HALL, INPUT_PULLUP);

  stepper.setMaxSpeed(SWING_MAX_SPEED);
  stepper.setAcceleration(ACCEL);
  stepper.setCurrentPosition(0);
  stepper.enableOutputs();

  loadPresetFixed();

  // ★初回ミストをする：次の原点確定後に1回だけ実行
  mistDue = true;
  nextMistMs = millis() + R.mist_period_ms; // 次回（2回目）は周期後
  Serial.println("[MIST] initial due (will run after first home)");

  enterHoming();
}

void loop()
{
  const uint32_t now = millis();

  // ★SUPPLY_MIST以外は強制OFF（回転中に出ない）
  if (mode != Mode::SUPPLY_MIST)
    mistOff();

  // ★ミスト予定時刻を過ぎたら「次の原点確定後」に1回だけ実行する
  if (!mistDue && (int32_t)(now - nextMistMs) >= 0)
  {
    mistDue = true;
    Serial.println("[MIST] due (will run after next home)");
  }

  // ---- HOMING ESCAPE ----
  if (mode == Mode::HOMING_ESCAPE)
  {
    if (now - homingStartedMs >= HOME_TIMEOUT_MS)
    {
      enterError("HOMING TIMEOUT (ESCAPE)");
      return;
    }

    stepper.runSpeed();

    if (!hallDetected())
    {
      if (++hallStable >= HALL_STABLE_COUNT)
      {
        hallStable = 0;
        enterHomingSearch();
      }
    }
    else
      hallStable = 0;
    return;
  }

  // ---- HOMING SEARCH ----
  if (mode == Mode::HOMING_SEARCH)
  {
    if (now - homingStartedMs >= HOME_TIMEOUT_MS)
    {
      enterError("HOMING TIMEOUT (SEARCH)");
      return;
    }

    // ★最大3回転でエラー：削除（見つかるまで回す。ただし3分タイムアウトは残る）
    stepper.runSpeed();

    if (hallDetected())
    {
      if (++hallStable >= HALL_STABLE_COUNT)
      {
        hallStable = 0;
        enterHomingDelaySteps();
      }
    }
    else
      hallStable = 0;
    return;
  }

  // ---- HOMING DELAY ----
  if (mode == Mode::HOMING_DELAY_STEPS)
  {
    if (now - homingStartedMs >= HOME_TIMEOUT_MS)
    {
      enterError("HOMING TIMEOUT (DELAY)");
      return;
    }

    stepper.runSpeed();

    long advanced = labs(stepper.currentPosition() - hallDelayStartPos);
    if (advanced >= HALL_DELAY_STEPS)
    {
      finishHomeNow();

      // ★ミスト予定が来ていたら 0->180->ミスト、来てなければ通常動作へ
      if (mistDue)
      {
        enterMoveToMistPos();
      }
      else
      {
        enterOsc();
      }
    }
    return;
  }

  // ---- MOVE TO 180 ----
  if (mode == Mode::MOVE_TO_MIST_POS)
  {
    stepper.run();
    if (stepper.distanceToGo() == 0)
    {
      // 180°到達してからだけミスト
      enterSupplyMist();
    }
    return;
  }

  // ---- SUPPLY MIST ----
  if (mode == Mode::SUPPLY_MIST)
  {
    if (now - supplyStartMs >= R.mist_on_ms)
    {
      mistOff();

      // ★ミスト実行完了：次回を予約
      mistDue = false;
      nextMistMs = supplyStartMs + R.mist_period_ms;
      Serial.println("[MIST] done -> scheduled next");

      // 0へ戻して通常動作へ復帰
      enterMoveTo0_afterMist();
    }
    return;
  }

  // ---- MOVE TO 0 ----
  if (mode == Mode::MOVE_TO_0)
  {
    stepper.run();
    if (stepper.distanceToGo() == 0)
    {
      // 0に戻ったら通常動作へ
      enterOsc();
    }
    return;
  }

  // ---- OSC ----
  if (mode == Mode::OSC_MOVE)
  {
    oscTick();
    return;
  }

  // ---- SPIN ----
  if (mode == Mode::SPIN_MOVE)
  {
    spinTick();
    return;
  }

  // ---- ERROR ----
}
