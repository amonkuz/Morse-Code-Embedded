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
const uint16_t modeButton = D5;
const uint32_t buzzer     = D13;
const uint16_t freq       = 500;
const uint8_t  MAX_LENGTH = 5;
const uint32_t DEBOUNCE   = 200;
const uint32_t RESET_TIME = 400;
const uint16_t DOT_MS     = 120;

enum Mode {
  TRANSLATE,
  TEST,
  LISTEN
};

//-------------------
// BEGIN UTILITY
//-------------------
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

//-------------------
// BEGIN GLOBAL MORSE DATA
//-------------------

// Decimal encoded Morse Code characters
// Characters 0-9, then A-Z
const uint8_t morseArray[36] = {
  32, 48, 56, 60, 62, 63, 47, 39, 35, 33,
  6, 23, 21, 11,  3, 29,  9, 31,  7, 24,
  10, 27,  4,  5,  8, 25, 18, 13, 15,  2,
  14, 30, 12, 22, 20, 19 
};

// Used in listen mode to store the character that the user is supposed to key back in.
char listenTarget;

// Morse code that the user inputs, LSB starts at 1
uint8_t  inputChar = 1;
// Total length of user input, cannot exceed 5 for standard A-Z and 0-9
uint8_t  inputLen  = 0;
// To keep track of reset timing
uint32_t lastInputTime = 0;

bool receiving = false; // Start not receiving any input

// State transition detection
bool previousDot = false;
bool previousDash = false;

//-------------------
// BEGIN TEST MODE DATA
//-------------------

// Mode change variables
Mode currentMode = TRANSLATE;
volatile uint32_t lastInterrupt = 0;
volatile bool modeChangeRequested = false;

const char testCharacters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
char testTarget[MAX_LENGTH + 1];
char testInput[MAX_LENGTH + 1];

uint8_t curTestPosition = 0;
uint8_t correctCount = 0;
uint32_t testStartTime = 0;
uint32_t testEndTime = 0;
bool testStarted = false;
bool testComplete = false;

//-------------------
// BEGIN USER FUNCTIONS
//-------------------

// Interrupt service routine for changing user mode
void modeChangeISR(){
  uint32_t curTime = millis();
  // If the debounce check is good, set the mode flag and reset last interrupt timestamp.
  if (curTime - lastInterrupt >= DEBOUNCE) {
    modeChangeRequested = true;
    lastInterrupt = curTime;
  }
}

// Returns the corresponding ascii character based off of the users 8 bit input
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

// Appends a bit to the input-string
void appendBit(uint8_t bit){
  uint32_t curTime = millis();

  // if input length exceeds max, ignore it
  if (inputLen >= MAX_LENGTH)
    return;
  // if test is complete, reject further input
  if (currentMode == TEST && testComplete)
    return;
  
  // If in test mode and the test hasn't started, begin the test timer.
  if (currentMode == TEST && !testStarted) {
    testStarted = true;
    testStartTime = curTime;
  }
  // logical shift left, OR with new input bit
  inputChar = (inputChar << 1) | bit;
  inputLen++;

  lastInputTime = curTime;
  receiving = true;
}

// Clears all inputs to their initialized values
void resetUserInputs(){
  inputChar = 1;
  inputLen = 0;
  receiving = false;
}

// displays 1 character to the I2C OLED
void displayChar(char c){
  display.print(c);
  display.display();
}

// Prints the current mode on the screen
void displayMode(){
  display.clearDisplay();
  display.setCursor(0,0);
  if (currentMode == TRANSLATE)
  {
    display.println("TRANSLATE MODE");
  }
  else if (currentMode == LISTEN)
  {
    display.println("LISTEN MODE");
  }
  else
  {
    display.println("TEST MODE");
  }
  display.display();
}

void beginTest(){
  for (uint8_t i = 0; i < MAX_LENGTH; i++) {
    // generate the radom sequence of 5 characters
    testTarget[i] = testCharacters[random(0, sizeof(testCharacters) - 1)];
    testInput[i] = '_';
  }
  // Terminate both strings.
  testTarget[MAX_LENGTH] = '\0';
  testInput[MAX_LENGTH] = '\0';

  curTestPosition = 0;
  correctCount = 0;
  // Time start zeroed
  testStartTime = 0;
  testEndTime = 0;

  testStarted = false;
  testComplete = false;
}

float calculateCPM(uint32_t curTime) {
  // Keep at 0 if the test never started
  if (!testStarted)
    return 0.0;

  uint32_t endTime;

  if (testComplete)
    endTime = testEndTime;
  else
    endTime = curTime;

  uint32_t elapsedTime = endTime - testStartTime;

  if (elapsedTime == 0)
    return 0.0;

  // return the value as CPM
  return (curTestPosition * 60000.0f) / elapsedTime;
}

// Draws the complete test-mode screen.
// Includes randomized target, user input, and CPM calc value
void displayTest(uint32_t curTime) {
  display.clearDisplay();
  display.setCursor(0, 0);

  display.print("Target: ");
  display.println(testTarget);

  display.print("Input:  ");
  display.println(testInput);

  if (testComplete)
    display.print("DONE ");
  else
    display.print("CPM: ");

  display.print(calculateCPM(curTime), 1);

  display.print("  ");
  display.print(correctCount);
  display.print("/");
  display.print(curTestPosition);

  display.display();
}

// Processes one decoded character during a test.
void processTestCharacter(char entered, uint32_t curTime) {
  if (testComplete)
    return;

  testInput[curTestPosition] = entered;

  if (entered == testTarget[curTestPosition])
    correctCount++;

  curTestPosition++;

  // Stop the timer after the final character.
  if (curTestPosition >= MAX_LENGTH) {
    testComplete = true;
    testEndTime = curTime;
  }

  displayTest(curTime);
}

void playMorse(char c) {
  // find the character in the lookup table
  uint8_t idx  = (c <= '9') ? c - '0' : c - 'A' + 10;
  uint8_t code = morseArray[idx];
  int8_t top = 7; // 7th bit is the "start"
  while (!(code & (1 << top))) top--;        // find the start-marker bit
  // run through the binary num, playing a different tone depending on 1 or zero
  for (int8_t b = top - 1; b >= 0; b--) {
    tone(buzzer, freq);
    // delay for 120 ms on dot, and 3*120 = 360ms on dash
    delay((code & (1 << b)) ? DOT_MS : 3 * DOT_MS);  // 1 = dot, 0 = dash
    noTone(buzzer);
    delay(DOT_MS);                           // gap between symbols
  }
}

void nextListenChar() {
  //get random character
  listenTarget = testCharacters[random(0, sizeof(testCharacters) - 1)];
  display.clearDisplay(); display.setCursor(0, 0);
  display.println("LISTEN MODE"); display.println("Listen...");
  display.display();
  // play the corresponding sound
  playMorse(listenTarget);
  display.println("Key it back:"); display.display();
}

void processListenCharacter(char entered) {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("LISTEN MODE");
  display.println(entered == listenTarget ? "Correct!" : "Wrong");
  display.print("You: ");    display.println(entered);
  display.print("Answer: "); display.println(listenTarget);
  display.display();
  delay(1500);
  nextListenChar();
}

void changeUserMode(){
  if (currentMode == TRANSLATE)
    currentMode = TEST;
  else if (currentMode == TEST)
    currentMode = LISTEN;
  else
    currentMode = TRANSLATE;

  // Discard any unfinished Morse character.
  resetUserInputs();

  previousDot = false;
  previousDash = false;

  noTone(buzzer);

  if (currentMode == TEST) {
    beginTest();
    displayTest(millis());
  }
  else if (currentMode == LISTEN) {
    nextListenChar();
  }
  else {
    displayMode();
  }
}

//-------------------
// BEGIN SETUP
//-------------------

void setup() {
  Serial.begin(115200);

  //Configure pin modes
  pinMode(dotButton, INPUT);
  pinMode(dashButton, INPUT);
  pinMode(modeButton, INPUT_PULLUP);
  pinMode(buzzer, OUTPUT);

  // Enable I2C pins on the Nucleo board
  Wire.begin();
  Wire.setClock(400000);

  // Configure the display
  display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.display();

  // Mode change interrupt triggers on button press, HIGH -> LOW
  attachInterrupt(digitalPinToInterrupt(modeButton), modeChangeISR, FALLING);
  randomSeed(analogRead(A0) ^ micros()); // seed randomizer for the modes

  displayMode();
}

//-------------------
// MAIN LOOP
//-------------------
void loop() {
  uint32_t curTime = millis();

  // If the mode change button pressed, switch modes
  if (modeChangeRequested)
  {
    noInterrupts();
    modeChangeRequested = false;
    interrupts();

    // Only change modes if the physical button is really pressed
    // This prevents the accidental change from voltage dip
    if (digitalRead(modeButton) == LOW) {
      changeUserMode();
    }
  }

  // Check if buttons states are high
  const bool dotState = digitalRead(dotButton) == HIGH;
  const bool dashState = digitalRead(dashButton) == HIGH;

  // If dot pressed, append 1 to input string
  if (dotState && !previousDot)
    appendBit(1);

  // If dash pressed, append 0 to input string.
  if (dashState && !previousDash)
    appendBit(0);  

  // Play a tone if either button state is HIGH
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

  // If receiving, button states are LOW, and RESET_TIME is surpassed, then decode the final user input
  if (receiving && !dotState && !dashState && (curTime - lastInputTime) >= RESET_TIME){
    char out = decode(inputChar);
    if (out == '\0')
      out = '?'; // unknown input 
    
    if (currentMode == TRANSLATE)
    {
      displayChar(out);
    }
    else if (currentMode == LISTEN)
    {
      processListenCharacter(out);
    }
    else // currentMode == TEST
    {
      processTestCharacter(out, curTime);
    }
    resetUserInputs();
  }
}