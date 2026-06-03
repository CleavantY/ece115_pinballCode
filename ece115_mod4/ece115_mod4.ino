#include <Servo.h>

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
  B11111100,
  B01100000,
  B11011010,
  B11110010,
  B01100110,
  B10110110,
  B10111110,
  B11100000,
  B11111110,
  B11110110,
};
// end 7seg proprietary stuff

// OOP approach of nonblocking code:
/*
  class NonblockingTimer{
    unsigned long lastTimeExecuted = 0;
  public:
    bool msUntilNextExecution(unsigned long waitTime){
      if(millis() - lastTimeExecuted > waitTime){
        lastTimeExecuted = millis();
        return true;
      } else {
        return false;
      }
    }
  };


  // instantiate timer variables
  NonblockingTimer someVarTimer;
  NonblockingTimer anotherVarTimer;
  // uses 3680
  // gv uses 232 dyn
*/



/*
  on startup; wait 3 seconds (intermission time; maybe have some idle animation for the 7seg display)

  go into round x
  - move downramp servo up, then down to let in ball
  - spin the motor (?) / other actuators on the playfield, white house detector on

  go to next round through ir detector in downramp area

  after y number of rounds, resets
*/


// uses 3600
// gv uses 224 dyn
// LTE: Last Time Executed; needed for nonblocking code
unsigned long LTEInitializeGame = 0;
unsigned long LTEFlashingScore = 0;
unsigned long LTETimerScore = 0;
unsigned long LTEIRLose = 0;
unsigned long LTEIRRamp = 0;
unsigned long LTEIRLoop = 0;
unsigned long LTESpeakerToneWait = 0;
unsigned long LTESpeakerOn = 0;

unsigned long LTEDebug1 = 0;
unsigned long LTEDebug2 = 0;

const uint8_t speakerToneDelay = 5;
bool speakerEmittingFlag = false;       // to silence speaker

// global vars for game logic
int8_t score = -1;
int currentRound = 0;
bool ballInPlay = false;
bool IdleFlashScoreOn = false;
bool nextRoundFlag = false;

Servo ballGates;
const uint8_t ballGatesPWMpin = 5;
const int ballGateDelay = 250; // adjust if needed

void setup() {
  // put your setup code here, to run once:
  Serial.begin(9600);
  pinMode(LED_BUILTIN,OUTPUT);

  // shift register pins for 7seg
  pinMode(SERPin,OUTPUT);
  pinMode(RCLKPin,OUTPUT);
  pinMode(SRCLKPin,OUTPUT);
  // writing HIGH to the bjt base turns each corresponding display
  pinMode(SegLeftEnablePin,OUTPUT);
  pinMode(SegRightEnablePin,OUTPUT);

  // Various IR input pins (interrupt compatible pins)
  pinMode(IRLosePin,INPUT_PULLUP);
  pinMode(IRRampUpPin,INPUT_PULLUP);
  pinMode(IRLoop,INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(IRLosePin), PZloseInterrupt, RISING);
  attachInterrupt(digitalPinToInterrupt(IRRampUpPin), playfieldActive, RISING);
  attachInterrupt(digitalPinToInterrupt(IRLoop), ballThroughLoop, RISING);

  pinMode(speakerPin,OUTPUT);

  ballGates.attach(ballGatesPWMpin);
  ballGates.write(0);
}

void loop() {
  // beginning of game; wait 5 seconds w idle animation (see below)
  while(waitUntilNextExecution(LTEInitializeGame,5000) || currentRound > 0){
    // active game loop
    if(waitUntilNextExecution(LTEDebug1,500)){
      Serial.println("game running");
      Serial.println("current round: " + String(currentRound));
      // Serial.println("IR LOSE PIN reading: " + String(digitalRead(IRLosePin)));
      // Serial.println(speakerEmittingFlag);  
    }
    
    //initial actions of the first round
    if(currentRound == 0){
      currentRound = 1;           // activate loop
      score = 0;                  // score from -1 to 0
      ballInPlay = false;        // timer to increment score
      LTETimerScore = millis();   // timer score incrementer starts at the beginning of the round
      nextRoundFlag = true;
      speakerEmittingFlag = false;
    }

    // spin motor + turn on actuators

    // IR detector white house (use interrupt pin)

    // INTERRUPT: increase round counter when IR sees losing ball; RISING EDGE
    // post interrupt, move ballToPlungerServo servo
    if(nextRoundFlag){
      ballToPlungerServo();
      nextRoundFlag = false;
      ballInPlay = false;
    }
    
    // timer increasing score, one point every 5 seconds; NEED A WAY TO TURN BACK ON AFTER LOST (another ir sensor?)
    if(waitUntilNextExecution(LTETimerScore,5000) && ballInPlay){
      score++;
    }

    intToDisplay(score);

    // singy songy type shit with buzzer?
  }

  ////////////////////////////////////////////////// END OF MAIN GAME LOOP

  if(waitUntilNextExecution(LTEDebug2,500)){
    Serial.println("idling");
    Serial.println("");
    Serial.println(speakerEmittingFlag);
  }

  speakerToneContinuous(1,50); // testing to see if theres any sound

  // turn off actuators + motors here?
  // if game isnt running, idle animations will run here:
  if(score == -1){
    // machine just turned on, have some idle animation playing in the 7seg displays
    if(waitUntilNextExecution(LTEFlashingScore,100)){
      loopingAnimation();
    }
  } else {
    // machine has already been played, flash the score every qtr second
    if(waitUntilNextExecution(LTEFlashingScore,250)){
      IdleFlashScoreOn = !IdleFlashScoreOn;
    }
    if(IdleFlashScoreOn){
      intToDisplay(score);
    } else {
      digitalWrite(SegRightEnablePin, LOW);
      digitalWrite(SegLeftEnablePin, LOW);
    }
  }

}

/* 
Returns `true` when waitTime amount of milliseconds has passed.
Each conditional this is embedded in needs its own corresponding "lastTimeExecuted" variable
*/
bool waitUntilNextExecution(unsigned long &lastTimeExecuted, unsigned long waitTime){
  if(millis() - lastTimeExecuted > waitTime){
    lastTimeExecuted = millis();
    return true;
  } else {
    return false;
  }
}

// IR sensor interrupt functions; executes when ball is
void PZloseInterrupt(){
  if(waitUntilNextExecution(LTEIRLose,1000) && currentRound > 0 && ballInPlay){
    currentRound++;
    ballInPlay = false;
    if(currentRound > 3){
      currentRound = 0;             // resets game; quit out of while loop
      LTEInitializeGame = millis(); // reset timer here so score can display for 5 seconds
    }
    Serial.print("INTERRUPTED");
    nextRoundFlag = true;
  }
}

void playfieldActive(){
  if(waitUntilNextExecution(LTEIRRamp,1000) && currentRound > 0){
    ballInPlay = true;//!ballInPlay; // just in case the ball falls back into the plunger area
  }
}

void ballThroughLoop(){
  if(waitUntilNextExecution(LTEIRLoop,1000) && currentRound > 0 && ballInPlay){
    score += 5;
  }
}

// blocking code allowing ball to plunger
void ballToPlungerServo(){
  ballGates.write(40);
  delay(ballGateDelay);
  ballGates.write(0);
}

//
void speakerToneContinuous(uint8_t tone,int toneDuration){
  static bool speakerOn = false;
  if(waitUntilNextExecution(LTESpeakerToneWait,tone) && speakerEmittingFlag){
    if(speakerOn){
      digitalWrite(speakerPin,speakerOn);
      speakerOn = false;
    } else {
      digitalWrite(speakerPin,speakerOn);
      speakerOn = true;
    }
  }

  if(waitUntilNextExecution(LTESpeakerOn,toneDuration)){
    speakerEmittingFlag = !speakerEmittingFlag;
  }
}

void speakerToneDiscrete(uint8_t tone, int toneDuration, uint8_t pulses){

}

//display functions
void outputDisplay(uint8_t binaryInput){
  // Outputs A-H from left to right according to binary input
  digitalWrite(RCLKPin,LOW);
  shiftOut(SERPin,SRCLKPin,LSBFIRST,binaryInput);
  digitalWrite(RCLKPin,HIGH);
}

void intToDisplay(int inputInt){
  // displays an integer from 0-99 onto the 7seg displays (must be nonblocking, continuously looped/ran)
  outputDisplay(numberToDisplay[inputInt % 10]);
  digitalWrite(SegRightEnablePin,HIGH); // turning on BJT for the right 7seg (LSB display)
  delay(1);
  //quit here; have bulshit run here; therefore no delays
  digitalWrite(SegRightEnablePin,LOW); 
  outputDisplay(numberToDisplay[(inputInt / 10) % 10]);
  digitalWrite(SegLeftEnablePin,HIGH); // turning on BJT for the left 7seg (MSB display)
  delay(1);
  // have bulshit run here; therefore no delays
  digitalWrite(SegLeftEnablePin,LOW);
}

void loopingAnimation(){
  static uint8_t outDisplay = B10000000;
  digitalWrite(SegRightEnablePin,HIGH);
  digitalWrite(SegLeftEnablePin,HIGH);
  if(outDisplay != B00000100){
    outDisplay = outDisplay >> 1;
  } else {
    outDisplay = B10000000;
  }
  outputDisplay(outDisplay);
}