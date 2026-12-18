/*
 * DL-USB Adapter firmware  -  V0
 * ThatOldPinball.com
 *
 * Hypseus Singe "-usbscoreboard" (3-byte serial packets over USB)
 *   ->  Cinematronics Dragon's Lair / Space Ace 16-pin scoreboard bus
 *       (D0-D3, A0-A2, DEN1, DEN2  ->  two ICM7218C/D chips)
 *
 * MCU    : WCH CH552G, running from USB 5V (all I/O at 5V levels)
 * Build  : Arduino IDE + ch55xduino board package
 *          Board:  CH552 Board
 *          USB Settings: "Default CDC"   (this firmware uses USBSerial)
 *          Clock:  24 MHz (internal)
 *
 * Hypseus command line (Linux / Pi):
 *     -usbscoreboard ACM 0 19200      (adapter shows up as /dev/ttyACM0)
 *   The baud number is required by Hypseus but ignored by USB CDC.
 *   The user needs permission on the port (add user to the "dialout" group).
 *
 * Packet from Hypseus:  { unit, digit, value }
 *   unit  : 0 = scoreboard, 1 = Space Ace annunciator (ignored here)
 *   digit : 0-15  (PLAYER1_0..5, PLAYER2_0..5, LIVES0, LIVES1, CREDITS1_0, CREDITS1_1)
 *   value : ASCII '0'-'9', '-', 'e', 'h', 'l', 'p', ' '
 *
 * The ICM7218 runs in Code B (pin 9 held mid-supply on the scoreboard), so:
 *   '0'-'9' -> 0-9, '-' -> A, 'e' -> B, 'h' -> C, 'l' -> D, 'p' -> E, ' ' -> F (blank)
 */

// ---------------- Pin map (ch55xduino numbering: port*10 + bit) ----------------
//  Signal   CH552G pin   Port    Scoreboard J1 pin
#define PIN_D0    14     // pin 2   P1.4  -> J1-4
#define PIN_D1    15     // pin 3   P1.5  -> J1-3
#define PIN_D2    16     // pin 4   P1.6  -> J1-2
#define PIN_D3    17     // pin 5   P1.7  -> J1-1
#define PIN_A0    30     // pin 8   P3.0  -> J1-7
#define PIN_A1    31     // pin 7   P3.1  -> J1-6
#define PIN_A2    11     // pin 9   P1.1  -> J1-5
#define PIN_DEN1  33     // pin 10  P3.3  -> J1-8  (IC1: player 1 score, lives)
#define PIN_DEN2  34     // pin 11  P3.4  -> J1-9  (IC2: player 2 score, credits)
#define PIN_ACT   32     // pin 1   P3.2  -> activity LED (active high)

#define FRAME_GAP_MS   5     // idle gap that forces a new packet to start
#define ACT_FLASH_MS   25    // activity LED on-time per update
#define LAMP_TEST_MS   800   // power-up "all 8s" lamp test

uint8_t  frame[3];
uint8_t  frameIdx = 0;
uint32_t lastByteMs = 0;
uint32_t actOffMs = 0;
bool     actOn = false;

// ----------------------------------------------------------------------------
// One write cycle to the scoreboard, the same way the Z80 does it:
// put data + address on the bus, pulse DENx low, data latches on the rising edge.
// ----------------------------------------------------------------------------
void busWrite(uint8_t chip, uint8_t addr, uint8_t nibble)
{
  digitalWrite(PIN_D0, (nibble & 0x01) ? HIGH : LOW);
  digitalWrite(PIN_D1, (nibble & 0x02) ? HIGH : LOW);
  digitalWrite(PIN_D2, (nibble & 0x04) ? HIGH : LOW);
  digitalWrite(PIN_D3, (nibble & 0x08) ? HIGH : LOW);
  digitalWrite(PIN_A0, (addr & 0x01) ? HIGH : LOW);
  digitalWrite(PIN_A1, (addr & 0x02) ? HIGH : LOW);
  digitalWrite(PIN_A2, (addr & 0x04) ? HIGH : LOW);
  delayMicroseconds(2);                       // setup time

  uint8_t den = (chip == 0) ? PIN_DEN1 : PIN_DEN2;
  digitalWrite(den, LOW);
  delayMicroseconds(3);                       // ICM7218 needs >= ~0.2-0.4 us; be generous
  digitalWrite(den, HIGH);                    // rising edge = latch
  delayMicroseconds(2);                       // hold time
}

// Hypseus ASCII -> ICM7218 Code B nibble
uint8_t asciiToCodeB(uint8_t c)
{
  if (c >= '0' && c <= '9') return c - '0';
  switch (c) {
    case '-':             return 0x0A;
    case 'e': case 'E':   return 0x0B;
    case 'h': case 'H':   return 0x0C;
    case 'l': case 'L':   return 0x0D;
    case 'p': case 'P':   return 0x0E;
    default:              return 0x0F;        // space or anything unknown = blank
  }
}

// Hypseus digit index (0-15) -> chip + address, matching the Cinematronics wiring
void writeDigit(uint8_t digit, uint8_t nibble)
{
  if (digit < 6)        busWrite(0, digit,     nibble);   // PLAYER1_0..5 (0 = MSB)
  else if (digit < 12)  busWrite(1, digit - 6, nibble);   // PLAYER2_0..5
  else if (digit == 12) busWrite(0, 6, nibble);           // LIVES0  (player 1 lives)
  else if (digit == 13) busWrite(0, 7, nibble);           // LIVES1  (player 2 lives)
  else if (digit == 14) busWrite(1, 6, nibble);           // CREDITS1_0
  else if (digit == 15) busWrite(1, 7, nibble);           // CREDITS1_1
}

void fillAll(uint8_t nibble)
{
  for (uint8_t d = 0; d < 16; d++) writeDigit(d, nibble);
}

void flashActivity()
{
  digitalWrite(PIN_ACT, HIGH);
  actOn = true;
  actOffMs = millis() + ACT_FLASH_MS;
}

void handleFrame()
{
  uint8_t unit  = frame[0];
  uint8_t digit = frame[1];
  uint8_t value = frame[2];

  if (unit == 0 && digit < 16) {
    writeDigit(digit, asciiToCodeB(value));
    flashActivity();
  }
  // unit 1 (Space Ace annunciator) is accepted but ignored on this adapter
}

void setup()
{
  // Strobes first, and high, so nothing gets written by accident at power-up
  pinMode(PIN_DEN1, OUTPUT);  digitalWrite(PIN_DEN1, HIGH);
  pinMode(PIN_DEN2, OUTPUT);  digitalWrite(PIN_DEN2, HIGH);

  pinMode(PIN_D0, OUTPUT);
  pinMode(PIN_D1, OUTPUT);
  pinMode(PIN_D2, OUTPUT);
  pinMode(PIN_D3, OUTPUT);
  pinMode(PIN_A0, OUTPUT);
  pinMode(PIN_A1, OUTPUT);
  pinMode(PIN_A2, OUTPUT);
  pinMode(PIN_ACT, OUTPUT);

  delay(50);                       // let the scoreboard's 470uF come up through the load switch

  // Lamp test: all 8s, then blank. The ICM7218 powers up with random RAM.
  digitalWrite(PIN_ACT, HIGH);
  fillAll(8);
  delay(LAMP_TEST_MS);
  fillAll(0x0F);
  digitalWrite(PIN_ACT, LOW);
}

void loop()
{
  while (USBSerial_available()) {
    uint8_t b = USBSerial_read();
    uint32_t now = millis();

    // Packets have no header, so a pause in the stream restarts the frame
    if (frameIdx != 0 && (now - lastByteMs) > FRAME_GAP_MS) frameIdx = 0;
    lastByteMs = now;

    // Byte-by-byte sanity checks keep us in sync if a byte is ever lost
    if (frameIdx == 0 && b > 1)  continue;                 // unit must be 0 or 1
    if (frameIdx == 1 && b > 15) { frameIdx = 0; continue; } // digit must be 0-15

    frame[frameIdx++] = b;
    if (frameIdx == 3) {
      frameIdx = 0;
      handleFrame();
    }
  }

  if (actOn && (int32_t)(millis() - actOffMs) >= 0) {
    digitalWrite(PIN_ACT, LOW);
    actOn = false;
  }
}
