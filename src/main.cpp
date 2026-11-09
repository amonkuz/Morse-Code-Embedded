#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

//-------------------
// BEGIN ALIASES
//-------------------

const uint8_t SCREEN_WIDTH    = 128;
const uint8_t SCREEN_HEIGHT   = 32;
const uint8_t SCREEN_ADDRESS  = 0x3C;
const int8_t  OLED_RESET      = -1;

const uint32_t dotButton  = D6;
const uint32_t dashButton = D7;
const uint32_t buzzer     = D13;
const uint16_t freq       = 500;
const uint8_t  MAX_LENGTH = 5;
const uint32_t DEBOUNCE   = 50;
const uint32_t RESET_TIME = 400;

//-------------------
// BEGIN UTILITY
//-------------------
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

//-------------------
// BEGIN GLOBAL DATA
//-------------------

// Decimal encoded Morse Code characters
// Characters 0-9, then A-Z
const uint8_t morseArray[36] = {
  32, 48, 56, 60, 62, 63, 47, 39, 35, 33,
  6, 23, 21, 11,  3, 29,  9, 31,  7, 24,
  10, 27,  4,  5,  8, 25, 18, 13, 15,  2,
  14, 30, 12, 22, 20, 19 
};


// Morse code that the user inputs
volatile uint8_t  inputChar = 1;
volatile uint8_t  inputLen  = 0;
// To keep track of reset timing
volatile uint32_t lastInputTime = 0;

volatile bool buzzerOn  = false;
volatile bool receiving = false;

// State transition detection
volatile bool previousDot = false;
volatile bool previousDash = false;

//-------------------
// BEGIN USER FUNCTIONS
//-------------------

char decode(uint8_t userInput){
  for (int i = 0; i < 36; i++){
    if (morseArray[i] == userInput){
      if (i < 10)
        return '0' + i;
      return 'A' + (i - 10);
    }
  }
  return '\0'; // Invalid character entered
}

void appendBit(uint8_t bit){
  uint32_t curTime = millis();

  if (inputLen >= MAX_LENGTH)
        return;
  
  inputChar = (inputChar << 1) | bit;
  inputLen++;

  lastInputTime = curTime;
  receiving = true;
}

void displayChar(char c){
  display.print(c);
  display.display();
}

//-------------------
// BEGIN SETUP
//-------------------

void setup() {
  Serial.begin(115200);

  pinMode(dotButton, INPUT);
  pinMode(dashButton, INPUT);
  pinMode(buzzer, OUTPUT);

  Wire.begin();
  Wire.setClock(400000);

  display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.display();
}

//-------------------
// MAIN LOOP
//-------------------
void loop() {
  uint32_t curTime      = millis();

  const bool dotState = digitalRead(dotButton) == HIGH;
  const bool dashState = digitalRead(dashButton) == HIGH;

  if (dotState && !previousDot)
    appendBit(1);

  if (dashState && !previousDash)
    appendBit(0);  

  bool playTone = dotState || dashState;

  if (playTone){
    tone(buzzer, freq);
  }
  else
  {
    noTone(buzzer);
  }

  // Begin the inter-letter wait when a pad is released.
  if ((!dotState && previousDot) || (!dashState && previousDash))
    lastInputTime = curTime;

  previousDot = dotState;
  previousDash = dashState;

  if (receiving && !dotState && !dashState && (curTime - lastInputTime) >= RESET_TIME){
    char out = decode(inputChar);
    if (out == '\0')
      out = '?';
    
    displayChar(out);
    inputChar = 1;
    inputLen = 0;
    receiving = false;
  }
}
