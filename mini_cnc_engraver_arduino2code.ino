#include <Arduino.h>

// ==========================================
// DUAL Z AXIS - ARDUINO UNO 2
// TWO 28BYJ-48 MOTORS
// TWO ULN2003 DRIVERS
// AUTOMATIC Z-ONLY RELAY
// ==========================================

// GRBL signals from Arduino 1
const byte Z_STEP_PIN = 2;
const byte Z_DIR_PIN  = 3;

// Relay module on Arduino 2
const byte RELAY_PIN = 7;

// BOTH ULN2003 DRIVERS
// IN1 = D8
// IN2 = D9
// IN3 = D10
// IN4 = D11

// ==========================================
// SETTINGS
// ==========================================

// true = HIGH activates relay
// false = LOW activates relay
const bool RELAY_ACTIVE_HIGH = true;

const bool DIR_HIGH_IS_Z_PLUS = true;
const bool REVERSE_BOTH_MOTORS = false;

// Allow relay time to switch ON
const unsigned long RELAY_SETTLE_MS = 200;

// Turn OFF after 500 ms without Z pulses
const unsigned long IDLE_OFF_US = 500000UL;

// ==========================================
// MOTOR SEQUENCE
// ==========================================

const byte seq[4] = {
  0b0011,
  0b0110,
  0b1100,
  0b1001
};

// ==========================================
// VARIABLES
// ==========================================

volatile byte motorPhase = 0;

volatile bool zStepRequested = false;
volatile bool motorReady = false;

volatile unsigned long lastStepMicros = 0;

volatile unsigned long receivedSteps = 0;
volatile unsigned long ignoredSteps = 0;

bool relayOn = false;
unsigned long relayStartMs = 0;

// ==========================================
// RELAY FUNCTION
// ==========================================

void setRelay(bool on) {

  digitalWrite(
    RELAY_PIN,
    (on == RELAY_ACTIVE_HIGH)
      ? HIGH : LOW
  );
}

// ==========================================
// Z STEP INTERRUPT
// ==========================================

void onZStep() {

  lastStepMicros = micros();

  receivedSteps++;

  // Request relay activation
  zStepRequested = true;

  // Ignore steps before relay is ready
  if (!motorReady) {
    ignoredSteps++;
    return;
  }

  bool dirHigh =
    (PIND & _BV(PD3)) != 0;

  int8_t direction =
    (dirHigh == DIR_HIGH_IS_Z_PLUS)
      ? 1 : -1;

  if (REVERSE_BOTH_MOTORS) {
    direction = -direction;
  }

  if (direction > 0) {
    motorPhase++;
  } else {
    motorPhase--;
  }

  motorPhase &= 3;

  // Output same phase to both drivers
  PORTB = (PORTB & 0xF0)
        | seq[motorPhase];
}

// ==========================================
// SETUP
// ==========================================

void setup() {

  // Set initial relay output OFF
  digitalWrite(
    RELAY_PIN,
    RELAY_ACTIVE_HIGH ? LOW : HIGH
  );

  pinMode(RELAY_PIN, OUTPUT);

  // Ensure relay OFF
  setRelay(false);

  pinMode(Z_STEP_PIN, INPUT);
  pinMode(Z_DIR_PIN, INPUT);

  // D8-D11 outputs
  PORTB &= 0xF0;
  DDRB |= 0x0F;

  motorPhase = 0;
  motorReady = false;
  zStepRequested = false;
  relayOn = false;

  Serial.begin(115200);

  attachInterrupt(
    digitalPinToInterrupt(Z_STEP_PIN),
    onZStep,
    RISING
  );

  Serial.println("DUAL Z AXIS READY");
  Serial.println("AUTOMATIC RELAY ENABLED");
  Serial.println("RELAY STARTS OFF");
  Serial.println("IDLE OFF: 500 MS");
  Serial.println("? = STATUS");
}

// ==========================================
// MAIN LOOP
// ==========================================

void loop() {

  // ========================================
  // AUTOMATIC RELAY ON
  // ========================================

  if (zStepRequested && !relayOn) {

    setRelay(true);

    relayOn = true;
    relayStartMs = millis();

    Serial.println("Z MOVEMENT REQUEST");
    Serial.println("RELAY ON");
  }

  // ========================================
  // RELAY SETTLING
  // ========================================

  if (relayOn && !motorReady) {

    if ((unsigned long)(
      millis() - relayStartMs
    ) >= RELAY_SETTLE_MS) {

      noInterrupts();

      PORTB = (PORTB & 0xF0)
            | seq[motorPhase];

      motorReady = true;

      interrupts();

      Serial.println("Z MOTOR READY");
    }
  }

  // ========================================
  // AUTOMATIC RELAY OFF
  // ========================================

  if (relayOn) {

    bool turnOff = false;

    noInterrupts();

    unsigned long idleTime =
      micros() - lastStepMicros;

    if (idleTime >= IDLE_OFF_US) {

      // Stop motor stepping
      motorReady = false;

      // Clear request for next movement
      zStepRequested = false;

      // Turn off both motor coil outputs
      PORTB &= 0xF0;

      turnOff = true;
    }

    interrupts();

    if (turnOff) {

      setRelay(false);
      relayOn = false;

      Serial.println("Z IDLE");
      Serial.println("RELAY OFF");
    }
  }

  // ========================================
  // STATUS
  // ========================================

  if (Serial.available() > 0) {

    char command = Serial.read();

    if (command == '?') {

      noInterrupts();

      unsigned long total = receivedSteps;
      unsigned long missed = ignoredSteps;
      bool ready = motorReady;

      interrupts();

      Serial.print("RELAY: ");
      Serial.println(
        relayOn ? "ON" : "OFF"
      );

      Serial.print("MOTOR READY: ");
      Serial.println(
        ready ? "YES" : "NO"
      );

      Serial.print("RECEIVED STEPS: ");
      Serial.println(total);

      Serial.print("IGNORED STEPS: ");
      Serial.println(missed);
    }
  }
}