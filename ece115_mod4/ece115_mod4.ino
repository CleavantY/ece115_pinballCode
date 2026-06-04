#include <SoftwareSerial.h>
#include <Servo.h>

// Mega Pins 50 and 51 DO support Pin-Change Interrupts, so SoftwareSerial will work here!
SoftwareSerial BoardSerial(50, 51); 

const uint8_t SERPin = 4;
const uint8_t RCLKPin = 3;
const uint8_t SRCLKPin = 2;
const uint8_t SegRightEnablePin = 10;
const uint8_t SegLeftEnablePin = 11;

const uint8_t IRLosePin = 19;
const uint8_t IRRampUpPin = 20;
const uint8_t IRLoop = 21;

const uint8_t speakerPin = 39;

byte numberToDisplay[10] = {
  B11111100, B01100000, B11011010, B11110010, B01100110,
  B10110110, B10111110, B11100000, B11111110, B11110110,
};

// Timers for non-blocking execution
unsigned long LTEInitializeGame = 0;
unsigned long LTEFlashingScore = 0;
unsigned long LTETimerScore = 0;
unsigned long LTEIRLose = 0;
unsigned long LTEIRRamp = 0;
unsigned long LTEIRLoop = 0;
unsigned long LTESpeakerToneWait = 0;
unsigned long LTESpeakerOn = 0;
unsigned long LTEDisplay = 0;

unsigned long LTEDebug1 = 0;
unsigned long LTEDebug2 = 0;

const uint8_t speakerToneDelay = 5;
bool speakerEmittingFlag = false;       

// Global vars for game logic (using volatile for variables modified inside interrupts)
int score = -1; 
volatile int currentRound = 0;
int numRounds = 3;
volatile bool ballInPlay = false; // Replaces timerActive from v1
bool IdleFlashScoreOn = false;
volatile bool nextRoundFlag = false;
bool gameOn = false;
volatile bool roundsOver = false;
bool rightOn = false; // Used for non-blocking multiplexing

// Interrupt debugging booleans
volatile bool debugPZInterrupt = false;
volatile bool debugPlayfieldActiveIRSensor = false;
volatile bool debugLoopIRSensor = false;

Servo ballGates;
const uint8_t ballGatesPWMpin = 5;
const int ballGateDelay = 250; 

// Function Prototypes
bool waitUntilNextExecution(unsigned long &lastTimeExecuted, unsigned long waitTime);
void PZloseInterrupt();
void playfieldActive();
void ballThroughLoop();
void ballToPlungerServo();
void speakerToneContinuous(uint8_t tone, int toneDuration);
void outputDisplay(uint8_t binaryInput);
void intToDisplay(int inputInt);
void loopingAnimation();

void setup() {
  Serial.begin(9600);
  pinMode(LED_BUILTIN, OUTPUT);

  pinMode(SERPin, OUTPUT);
  pinMode(RCLKPin, OUTPUT);
  pinMode(SRCLKPin, OUTPUT);
  pinMode(SegLeftEnablePin, OUTPUT);
  pinMode(SegRightEnablePin, OUTPUT);

  pinMode(IRLosePin, INPUT_PULLUP);
  pinMode(IRRampUpPin, INPUT_PULLUP);
  pinMode(IRLoop, INPUT_PULLUP);
  
  attachInterrupt(digitalPinToInterrupt(IRLosePin), PZloseInterrupt, RISING);
  attachInterrupt(digitalPinToInterrupt(IRRampUpPin), playfieldActive, RISING);
  attachInterrupt(digitalPinToInterrupt(IRLoop), ballThroughLoop, RISING);

  pinMode(speakerPin, OUTPUT);

  ballGates.attach(ballGatesPWMpin);
  ballGates.write(0);

  BoardSerial.begin(9600);   
  Serial.println("Master Scoreboard Board Initialized. Waiting for data...");
}

void loop() {

  ////////////////////////// DEBUGGING LOGIC ////////////////////////
  if(debugPZInterrupt) {
    Serial.print("\n\nPiazzo Sensor INTERRUPT called, round over...\n\n");
    debugPZInterrupt = false;
  }
  if(debugPlayfieldActiveIRSensor) {
    Serial.print("\n\nPlayfield IR sensor INTERRUPT called, playfield is now active...\n\n");
    debugPlayfieldActiveIRSensor = false;
  }
  if(debugLoopIRSensor) {
    Serial.print("\n\nLoop IR sensor INTERRUPT called, increasing score...\n\n");
    debugLoopIRSensor = false;
  }
  ///////////////////////////////////////////////////////////////////

  // Start initialization sequence if needed
  if(currentRound == 0 && !roundsOver && !gameOn){
    currentRound = 1;           
    score = 0;                  
    ballInPlay = false;        
    LTETimerScore = millis();   
    nextRoundFlag = true;
    gameOn = true;
  }

  /////////////////////////////// MAIN GAME LOGIC ////////////////////////////////////
  if(gameOn && !roundsOver) {
    
    if(waitUntilNextExecution(LTEDebug1, 500)){
      Serial.println("game running");
      Serial.println("current round: " + String(currentRound));
    }

    if(nextRoundFlag){
      Serial.print("\n\nActivating plunger servo mechanism...\n\n");
      ballToPlungerServo();
      nextRoundFlag = false;
      ballInPlay = false; 
    }
    
    // Time-based scoring
    if(waitUntilNextExecution(LTETimerScore, 5000) && ballInPlay){
      score++;
    }

    // Read Bopper/Target data from the other board
    if (BoardSerial.available() > 0) {
      char incomingByte = BoardSerial.read(); 
      
      switch (incomingByte) {
        case '1': score += 3; Serial.println("Bopper 1 Hit! +3 pts"); break;
        case '2': score += 3; Serial.println("Bopper 2 Hit! +3 pts"); break;
        case '3': score += 3; Serial.println("Bopper 3 Hit! +3 pts"); break;
        case '4': score += 3; Serial.println("Target 4 Hit! +3 pts"); break;
        default: break;
      }
      Serial.print("Current Score: ");
      Serial.println(score);
    }

    // Continuously update display in a non-blocking way
    if(waitUntilNextExecution(LTEDisplay, 8)) {
      intToDisplay(score);
    }
  }
  /////////////////////////// END OF MAIN GAME LOGIC /////////////////////////////////


  /////////////////////////// IDLE & GAME OVER STATE /////////////////////////////////
  if(!gameOn && !roundsOver){
    // Machine just turned on, waiting for round 1
    if(waitUntilNextExecution(LTEFlashingScore, 100)){
      loopingAnimation();
    }
  } 
  
  if(roundsOver){
    // Game over, flash the final score
    if(waitUntilNextExecution(LTEFlashingScore, 250)){
      IdleFlashScoreOn = !IdleFlashScoreOn;
    }
    
    if(IdleFlashScoreOn){
      if(waitUntilNextExecution(LTEDisplay, 8)) {
        intToDisplay(score);
      }
    } else {
      digitalWrite(SegRightEnablePin, LOW);
      digitalWrite(SegLeftEnablePin, LOW);
    }
  }
  ////////////////////////////////////////////////////////////////////////////////////

  speakerToneContinuous(1, 50); 
} 

// Utility Functions
bool waitUntilNextExecution(unsigned long &lastTimeExecuted, unsigned long waitTime){
  if(millis() - lastTimeExecuted > waitTime){
    lastTimeExecuted = millis();
    return true;
  } else {
    return false;
  }
}

// IR sensor interrupt functions
void PZloseInterrupt(){
  if(waitUntilNextExecution(LTEIRLose, 1000) && currentRound > 0 && ballInPlay){
    currentRound++;
    ballInPlay = false;
    
    if(currentRound > numRounds){
      roundsOver = true;
      gameOn = false;
      currentRound = 0;             
      LTEInitializeGame = millis(); 
    }
    
    debugPZInterrupt = true;
    nextRoundFlag = true;
  }
}

void playfieldActive(){
  if(waitUntilNextExecution(LTEIRRamp, 1000) && currentRound > 0){
    ballInPlay = true; 
  }
  debugPlayfieldActiveIRSensor = true;
}

void ballThroughLoop(){
  if(waitUntilNextExecution(LTEIRLoop, 1000) && currentRound > 0 && ballInPlay){
    score += 5;
  }
  debugLoopIRSensor = true;
}

void ballToPlungerServo(){
  ballGates.write(40);
  delay(ballGateDelay);
  ballGates.write(0);
}

void speakerToneContinuous(uint8_t tone, int toneDuration){
  static bool speakerOn = false;
  if(waitUntilNextExecution(LTESpeakerToneWait, tone) && speakerEmittingFlag){
    speakerOn = !speakerOn;
    digitalWrite(speakerPin, speakerOn);
  }

  if(waitUntilNextExecution(LTESpeakerOn, toneDuration)){
    speakerEmittingFlag = !speakerEmittingFlag;
  }
}

void outputDisplay(uint8_t binaryInput){
  digitalWrite(RCLKPin, LOW);
  shiftOut(SERPin, SRCLKPin, LSBFIRST, binaryInput);
  digitalWrite(RCLKPin, HIGH);
}

// Merged non-blocking display code: takes the int, and uses the rightOn boolean toggle
void intToDisplay(int inputInt) {
  if(rightOn) {
    digitalWrite(SegRightEnablePin, LOW); 
    outputDisplay(numberToDisplay[(inputInt / 10) % 10]);
    digitalWrite(SegLeftEnablePin, HIGH);
    rightOn = false;
  } else {
    digitalWrite(SegLeftEnablePin, LOW);
    outputDisplay(numberToDisplay[inputInt % 10]);
    digitalWrite(SegRightEnablePin, HIGH);
    rightOn = true;
  }
}

void loopingAnimation(){
  static uint8_t outDisplay = B10000000;
  digitalWrite(SegRightEnablePin, HIGH);
  digitalWrite(SegLeftEnablePin, HIGH);
  if(outDisplay != B00000100){
    outDisplay = outDisplay >> 1;
  } else {
    outDisplay = B10000000;
  }
  outputDisplay(outDisplay);
}