/*
  sensor_sleep.ino  -  SENSOR node with sleep between readings

  Each cycle:
    1. A timer wakes the node
    2. Power on the RS485 module (WB_IO2), read the soil sensor, power it off
    3. Send the reading over LoRa and wait until it's sent
    4. Put the radio to sleep
    5. Wait for the next timer tick. While loop() waits, FreeRTOS puts the
       processor into its low-power sleep.

  Message format (same as before): S1,<msg #>,<temp C>,<moisture %>
  Libraries: SX126x-Arduino, ArduinoModbus, ArduinoRS485
*/
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <SX126x-RAK4630.h>
#include <SPI.h>
#include <ArduinoRS485.h>
#include <ArduinoModbus.h>

// ---------- Settings ----------
#define TEST_SEND_INTERVAL_MS  (20UL * 1000UL)          // 20 s for bench testing
#define SEND_INTERVAL_MS (60UL * 60UL * 1000UL) // 60 minutes (1hr) in the field
#define TEST_DURATION_MS  (30UL * 60UL * 1000UL)    // fast readings for the first 30 minutes
#define SENSOR_MAX_WARMUP_MS  8000                 // max time for the RS485 module and sensor to start

// LoRa settings: must match BASE. Copy your current values here.
#define RF_FREQUENCY          915000000  // Hz
#define TX_OUTPUT_POWER 22		// dBm
#define LORA_BANDWIDTH 0		// [0: 125 kHz, 1: 250 kHz, 2: 500 kHz, 3: Reserved]
#define LORA_SPREADING_FACTOR 12 // [SF7..SF12]
#define LORA_CODINGRATE 1		// [1: 4/5, 2: 4/6,  3: 4/7,  4: 4/8]
#define LORA_PREAMBLE_LENGTH 8	// Same for Tx and Rx
#define LORA_SYMBOL_TIMEOUT 0	// Symbols
#define LORA_FIX_LENGTH_PAYLOAD_ON false
#define LORA_IQ_INVERSION_ON false
#define TX_TIMEOUT_VALUE      3000

// ---------- State ----------
static RadioEvents_t RadioEvents;
static uint8_t TxdBuffer[64];

SemaphoreHandle_t wakeEvent;     // the timer "gives" this to wake loop()
SoftwareTimer wakeTimer;
volatile bool txBusy = false;
uint32_t counter = 0;
bool testMode = true;            // true during the first 30 minutes

void OnTxDone(void);
void OnTxTimeout(void);

// Runs when the timer fires: wake up loop()
void wakeUp(TimerHandle_t unused)
{
  (void)unused;
  xSemaphoreGive(wakeEvent);
}

void setup()
{
  pinMode(WB_IO2, OUTPUT);
  digitalWrite(WB_IO2, LOW);           // RS485 module off until it's needed

  //TEST BLUE LED to see how long awake mode is:
  //pinMode(LED_BLUE, OUTPUT);
  //digitalWrite(LED_BLUE, LOW);     // off at start

  Serial.begin(115200);
  while (!Serial && millis() < 3000) { delay(10); }   // only waits at power-up
  Serial.println("SENSOR with sleep mode");

  ModbusRTUClient.begin(9600);

  // Radio setup, same as before
  lora_rak4630_init();
  RadioEvents.TxDone    = OnTxDone;
  RadioEvents.TxTimeout = OnTxTimeout;
  RadioEvents.RxDone    = NULL;
  RadioEvents.RxTimeout = NULL;
  RadioEvents.RxError   = NULL;
  RadioEvents.CadDone   = NULL;
  Radio.Init(&RadioEvents);
  Radio.SetChannel(RF_FREQUENCY);
  Radio.SetTxConfig(MODEM_LORA, TX_OUTPUT_POWER, 0, LORA_BANDWIDTH,
                    LORA_SPREADING_FACTOR, LORA_CODINGRATE,
                    LORA_PREAMBLE_LENGTH, LORA_FIX_LENGTH_PAYLOAD_ON,
                    true, 0, 0, LORA_IQ_INVERSION_ON, TX_TIMEOUT_VALUE);
  Radio.Sleep();                        // radio sleeps until the first send

  // Wake-up timer, repeating every SEND_INTERVAL_MS
  wakeEvent = xSemaphoreCreateBinary();
  wakeTimer.begin(TEST_SEND_INTERVAL_MS, wakeUp);
  Serial.println("Test mode: a reading every 20 s for 30 minutes");
  wakeTimer.start();

  xSemaphoreGive(wakeEvent);            // take the first reading right away
}

void loop()
{
  // Sleep here until the timer wakes us
  if (xSemaphoreTake(wakeEvent, portMAX_DELAY) != pdTRUE) return;
  //digitalWrite(LED_BLUE, HIGH);           // TEST awake: LED on TEST
  //uint32_t awakeStart = millis();         // TEST ASWELL


  // 1. Power the RS485 module, read the sensor, power it off
  digitalWrite(WB_IO2, HIGH);
  String msg = readSensor();
  digitalWrite(WB_IO2, LOW);

  // 2. Send, then wait until the radio is done (5 s at most)
  sendMessage(msg);
  uint32_t start = millis();
  while (txBusy && millis() - start < 5000) { delay(10); }

  // 3. Radio to sleep. Then loop() starts over and waits for the timer.
  Radio.Sleep();
  //TEST PRINTING AWAKE TIMES TO SERIAL
  //Serial.print("Awake for ");
  //Serial.print(millis() - awakeStart);
  //Serial.println(" ms");
  //digitalWrite(LED_BLUE, LOW);            // going back to sleep: LED off

  // After 30 minutes, switch from test readings to the field interval
  if (testMode && millis() >= TEST_DURATION_MS) {
    testMode = false;
    wakeTimer.setPeriod(SEND_INTERVAL_MS);
    Serial.println("Test mode over: a reading every 60 minutes");
  }
}

// Read the soil sensor and build the message, e.g. "S1,4,21.4,35.2"
String readSensor()
{
  counter++;
  String msg = "S1," + String(counter) + ",";


  uint32_t start = millis();
  while(millis()-start<SENSOR_MAX_WARMUP_MS){
    if (ModbusRTUClient.requestFrom(1, HOLDING_REGISTERS, 0x00, 2)) {
      short rawMoisture = ModbusRTUClient.read();    // 1st register = moisture
      short rawTemp     = ModbusRTUClient.read();    // 2nd register = temperature
      msg += String(rawTemp / 10.0, 1) + "," + String(rawMoisture / 10.0, 1);

      //TEST print lines
      //Serial.print("Sensor answered after ");
      //Serial.print(millis() - start);
      //Serial.println(" ms");

      return msg;
    }
    delay(200);
  }
  msg += "ERR,ERR";
  Serial.print("Modbus error: ");
  Serial.println(ModbusRTUClient.lastError());
  return msg;
}

void sendMessage(const String &msg)
{
  Serial.print("Sending: ");
  Serial.println(msg);
  msg.getBytes(TxdBuffer, sizeof(TxdBuffer));
  txBusy = true;
  Radio.Send(TxdBuffer, msg.length());
}

void OnTxDone(void)
{
  Serial.println("OnTxDone");
  txBusy = false;
}

void OnTxTimeout(void)
{
  Serial.println("OnTxTimeout");
  txBusy = false;
}
