/* Smart Temperature, Pulse and HRV Monitor - Arduino Uno
   MAX30102: SDA 11, SCL 10    MLX90614: SDA 9, SCL 8    Buzzer: 7
   OLED 1 (readings): SCK 6, SDA 5    OLED 2 (waveform): SCK 4, SDA 3
   Optional mute button: pin 2 to GND
   Library needed: U8g2. Educational prototype, not a medical device. */

#include <U8x8lib.h>

U8X8_SSD1306_128X64_NONAME_SW_I2C oled1(6, 5, U8X8_PIN_NONE);  // clock, data
U8X8_SSD1306_128X64_NONAME_SW_I2C oled2(4, 3, U8X8_PIN_NONE);

const byte BUZZER = 7, LED = 13, BTN = 2;

// ---------- small software I2C for the two sensors ----------
struct Bus { byte sda, scl; };
const Bus HR = {11, 10}, IRT = {9, 8};

void lo(byte p) { digitalWrite(p, LOW); pinMode(p, OUTPUT); delayMicroseconds(2); }
void hi(byte p) { pinMode(p, INPUT); delayMicroseconds(2); }  // module pull-up

void i2cStart(Bus b) { hi(b.sda); hi(b.scl); lo(b.sda); lo(b.scl); }
void i2cStop(Bus b)  { lo(b.sda); hi(b.scl); hi(b.sda); }

bool i2cWrite(Bus b, byte v) {
  for (byte i = 0; i < 8; i++, v <<= 1) {
    if (v & 0x80) hi(b.sda); else lo(b.sda);
    hi(b.scl); lo(b.scl);
  }
  hi(b.sda); hi(b.scl);
  bool ack = !digitalRead(b.sda);
  lo(b.scl);
  return ack;
}

byte i2cRead(Bus b, bool ack) {
  byte v = 0;
  hi(b.sda);
  for (byte i = 0; i < 8; i++) {
    hi(b.scl);
    v = (v << 1) | digitalRead(b.sda);
    lo(b.scl);
  }
  if (ack) lo(b.sda); else hi(b.sda);
  hi(b.scl); lo(b.scl); hi(b.sda);
  return v;
}

bool readRegs(Bus b, byte addr, byte reg, byte *buf, byte n) {
  i2cStart(b);
  bool ok = i2cWrite(b, addr << 1) && i2cWrite(b, reg);
  if (ok) {
    i2cStart(b);
    ok = i2cWrite(b, (addr << 1) | 1);
    if (ok) for (byte i = 0; i < n; i++) buf[i] = i2cRead(b, i < n - 1);
  }
  i2cStop(b);
  return ok;
}

void hrWrite(byte reg, byte val) {
  i2cStart(HR);
  i2cWrite(HR, 0x57 << 1); i2cWrite(HR, reg); i2cWrite(HR, val);
  i2cStop(HR);
}

bool hrBegin() {
  byte id = 0;
  if (!readRegs(HR, 0x57, 0xFF, &id, 1) || id != 0x15) return false;
  hrWrite(0x09, 0x40); delay(100);   // reset
  hrWrite(0x08, 0x50);               // average 4, rollover
  hrWrite(0x0A, 0x2F);               // 400 sps -> 100 per second
  hrWrite(0x0C, 0x1F); hrWrite(0x0D, 0x1F);  // LED current
  hrWrite(0x04, 0); hrWrite(0x05, 0); hrWrite(0x06, 0);
  hrWrite(0x09, 0x03);               // red + IR
  return true;
}

float readTemp() {  // returns -100 on error
  byte d[3];
  if (!readRegs(IRT, 0x5A, 0x07, d, 3) || (d[1] & 0x80)) return -100;
  return (d[0] | (d[1] << 8)) * 0.02 - 273.15;
}

// ---------- measurement state ----------
float dc = 0, smooth = 0, amp = 0;
unsigned long sampleNo = 0, fingerStart = 0, lastBeat = 0;
bool finger = false, armed = false, muted = false;
long irValue = 0;
byte lost = 0;
int bpm = 0, lastMs = 0;
long diffs[20];
byte count = 0, pos = 0;

float temps[5], temp = -100;
byte tCount = 0, tPos = 0;

// baseline
float baseBpm = 0, baseTemp = 0, baseRmssd = 0, sumBpm = 0;
int calBeats = 0;
byte hotCount = 0, hrBadCount = 0;
bool alarm = false;

int rmssd() {
  if (count < 5) return 0;
  float s = 0;
  for (byte i = 0; i < count; i++) s += diffs[i];
  return sqrt(s / count);
}

void resetPulse() {
  bpm = 0; lastMs = 0; lastBeat = 0; count = 0; pos = 0;
  amp = 0; smooth = 0; armed = false; hrBadCount = 0;
}

void onBeat() {
  long ms = (sampleNo - lastBeat) * 10;
  if (lastBeat && ms >= 300 && ms <= 2000) {
    if (!lastMs || abs(ms - lastMs) < lastMs * 3L / 10) {  // reject artifacts
      int now = 60000L / ms;
      bpm = bpm ? (bpm * 4 + now) / 5 : now;
      if (lastMs) {
        long d = ms - lastMs;
        diffs[pos] = d * d;
        pos = (pos + 1) % 20;
        if (count < 20) count++;
      }
      if (!baseBpm) {
        sumBpm += now;
        if (++calBeats >= 15) baseBpm = sumBpm / calBeats;
      } else {
        bool bad = bpm > baseBpm + 30 || bpm < baseBpm - 20;
        hrBadCount = bad ? min(hrBadCount + 1, 10) : 0;
      }
    }
    lastMs = ms;
    if (baseBpm && !baseRmssd) baseRmssd = rmssd();
  } else {
    lastMs = 0;
  }
  lastBeat = sampleNo;
}

// ---------- waveform on OLED 2 ----------
byte tiles[6][8];
byte col = 0, lastY = 24;

void plot(float v) {
  int y = amp > 20 ? 24 - (int)(v * 20 / amp) : 24;
  y = constrain(y, 0, 47);
  byte x = col % 8;
  for (byte r = 0; r < 6; r++) tiles[r][x] = 0;
  for (int i = min(y, (int)lastY); i <= max(y, (int)lastY); i++)
    tiles[i / 8][x] |= 1 << (i % 8);
  lastY = y;
  if (x == 7)
    for (byte r = 0; r < 6; r++) oled2.drawTile(col / 8, r + 2, 1, tiles[r]);
  col = (col + 1) % 128;
}

void readPulse() {
  byte wr, rd, d[6];
  if (!readRegs(HR, 0x57, 0x04, &wr, 1)) return;
  if (!readRegs(HR, 0x57, 0x06, &rd, 1)) return;
  byte n = (wr - rd) & 31;
  while (n--) {
    if (!readRegs(HR, 0x57, 0x07, d, 6)) return;
    long ir = (((long)d[3] << 16) | ((long)d[4] << 8) | d[5]) & 0x3FFFF;
    sampleNo++;
    irValue = ir;
    bool touch = ir > 30000;
    if (touch) {
      lost = 0;
      if (!finger) { finger = true; fingerStart = sampleNo; dc = ir; }
    } else if (finger) {
      lastMs = 0;
      if (++lost > 50) { finger = false; resetPulse(); }  // gone for 0.5 s
    }

    if (finger && touch) {
      dc += (ir - dc) * 0.05;
      smooth = 0.7 * smooth + 0.3 * (dc - ir);
      if (sampleNo - fingerStart > 200) {  // let the signal settle
        amp = max(smooth, amp * 0.995);
        if (smooth < 0) armed = true;
        if (armed && amp > 20 && smooth > amp * 0.5 &&
            sampleNo - lastBeat > 27) {
          armed = false;
          onBeat();
        }
      }
    }
    if (sampleNo % 2 == 0) plot(finger ? smooth : 0);
    Serial.print(F("Wave:"));
    Serial.println(finger ? smooth : 0);
  }
}

// ---------- temperature ----------
void updateTemp() {
  float t = readTemp();
  if (t < 30 || t > 45) {  // nobody in front of the sensor
    temp = t; tCount = 0; tPos = 0; hotCount = 0;
    return;
  }
  temps[tPos] = t;
  tPos = (tPos + 1) % 5;
  if (tCount < 5) tCount++;
  float s = 0;
  for (byte i = 0; i < tCount; i++) s += temps[i];
  temp = s / tCount;
  if (!baseTemp && tCount == 5) baseTemp = temp;
  bool hot = temp > 38.0 || (baseTemp && temp > baseTemp + 1.5);
  hotCount = hot ? min(hotCount + 1, 10) : 0;
}

// ---------- screen 1: one line per call ----------
void showLine(byte row, const char *text) {
  char out[17];
  snprintf(out, sizeof(out), "%-16s", text);
  oled1.drawString(0, row, out);
}

void updateScreen() {
  static byte line = 0;
  char s[17], num[8];
  bool noPulse = !finger || (sampleNo - lastBeat > 1000);
  switch (line) {
    case 0:
      if (temp < -50) strcpy(s, "Temp: ERROR");
      else {
        dtostrf(temp, 4, 1, num);
        snprintf(s, sizeof(s), "Skin: %s C", num);
      }
      showLine(0, s);
      break;
    case 1:
      if (noPulse) strcpy(s, "PLACE FINGER");
      else snprintf(s, sizeof(s), "BPM : %d", bpm);
      showLine(2, s);
      break;
    case 2:
      snprintf(s, sizeof(s), "HRV : %d ms", noPulse ? 0 : rmssd());
      showLine(3, s);
      break;
    case 3: {
      int r = noPulse ? 0 : rmssd();
      if (!r || !baseRmssd) strcpy(s, "Stress: --");
      else if (r < baseRmssd * 0.7) strcpy(s, "Stress: HIGH");
      else strcpy(s, "Stress: NORMAL");
      showLine(5, s);
      break;
    }
    case 4:
      if (alarm) strcpy(s, muted ? "ALERT (muted)" : "** ALERT **");
      else if (!baseBpm) snprintf(s, sizeof(s), "Calibrating %d/15", calBeats);
      else strcpy(s, "Status: OK");
      showLine(7, s);
      break;
    case 5:
      snprintf(s, sizeof(s), "IR: %ld", irValue);
      showLine(6, s);
      break;
  }
  line = (line + 1) % 6;
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER, OUTPUT);
  pinMode(LED, OUTPUT);
  pinMode(BTN, INPUT_PULLUP);
  oled1.begin(); oled2.begin();
  oled1.setFont(u8x8_font_chroma48medium8_r);
  oled2.setFont(u8x8_font_chroma48medium8_r);
  oled2.drawString(0, 0, "PULSE WAVE");
  while (!hrBegin()) {
    showLine(0, "MAX30102 missing");
    delay(1000);
  }
  oled1.clear();
}

void loop() {
  static unsigned long tTemp = 0, tScreen = 0;
  readPulse();

  if (millis() - tTemp >= 2000) { tTemp = millis(); updateTemp(); }

  alarm = hotCount >= 3 || hrBadCount >= 3;
  if (digitalRead(BTN) == LOW) muted = true;
  if (!alarm) muted = false;
  digitalWrite(BUZZER, alarm && !muted && millis() % 1000 < 200);
  digitalWrite(LED, alarm);

  if (millis() - tScreen >= 120) { tScreen = millis(); updateScreen(); }
}