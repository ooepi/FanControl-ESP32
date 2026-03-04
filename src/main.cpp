#include <Arduino.h>
#include <RotaryEncoder.h>
#include <OneButton.h>
#include <WiFi.h>
#include <WebServer.h>
#include "U8g2lib.h"

// Bitmap definitions for icons
static const unsigned char image_AlertIcon_bits[] = {0x10,0x00,0x38,0x00,0x28,0x00,0x6c,0x00,0x6c,0x00,0xfe,0x00,0xee,0x00,0xff,0x01};
static const unsigned char image_IconCPU_bits[] = {0x18,0x55,0x00,0x24,0x55,0x00,0xb4,0xff,0x00,0x24,0x80,0x03,0xb4,0xbf,0x00,0xa4,0xa0,0x03,0xb4,0xa0,0x00,0xa4,0xa0,0x03,0xb4,0xa0,0x00,0x24,0xa0,0x03,0x42,0xbe,0x00,0x8d,0x80,0x03,0x85,0xfe,0x00,0x81,0x54,0x00,0x42,0x54,0x00,0x3c,0x00,0x00};
static const unsigned char image_IconGPU_bits[] = {0x18,0x00,0x00,0x24,0x00,0x00,0xb4,0xff,0x01,0x24,0x00,0x02,0xb4,0x31,0x02,0xa4,0x49,0x02,0x34,0xa4,0x02,0xa4,0x95,0x02,0x34,0x48,0x02,0x24,0x31,0x02,0x42,0x00,0x02,0x8d,0xfe,0x03,0x85,0x50,0x01,0x81,0xde,0x01,0x42,0x00,0x00,0x3c,0x00,0x00};
static const unsigned char image_IconWIFI_bits[] = {0xfc,0x03,0x02,0x04,0xf9,0x09,0x04,0x02,0xf0,0x00,0x08,0x01,0x60,0x00,0x60,0x00};
static const unsigned char image_SyncIcon_bits[] = {0x1e,0x01,0x1c,0x02,0x1e,0x02,0x17,0x06,0x43,0x07,0xc2,0x03,0xc2,0x01,0xc4,0x03};
static const unsigned char image_IconAuto_bits[] = {0x80,0x3f,0x00,0xcc,0xff,0x00,0xde,0xf0,0x01,0x1e,0xc0,0x03,0x0c,0x80,0x07,0x00,0x06,0x07,0x06,0x06,0x0e,0x07,0x0f,0x0e,0x03,0x0f,0x0c,0x83,0x19,0x0c,0x83,0x19,0x0c,0x83,0x1f,0x0c,0xc7,0x30,0x0e,0xc7,0x30,0x0e,0x0e,0x00,0x07,0x1e,0x80,0x07,0x3c,0xc0,0x03,0xf8,0xf0,0x01,0xf0,0xff,0x00,0xc0,0x3f,0x00};

const char* ssid = "<YOUR_WIFI_NAME>";
const char* password = "<YOUR_WIFI_PASSWORD>";

WebServer server(80);

// OLED display object for SH1106-based OLED
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

bool autoMode = true; // Flag to track if in automatic mode
bool menuMode = false; // Flag to track if in menu mode
bool standbyMode = false; // Flag to track if in standby mode
int menuSelection = 0; // 0 = Back, 1 = Standby

float cpuTemp = 0;
float gpuTemp = 0;
int autoFanSpeedPercent = 0; // Fan speed percentage received from computer in auto mode
int standbyFanSpeed = 0; // Store fan speed before standby
bool standbyAutoMode = true; // Store auto mode before standby

// Data reception tracking
unsigned long lastDataReceived = 0;
const unsigned long DATA_TIMEOUT = 10000; // 10 seconds timeout
bool hasReceivedData = false;

const float MIN_TEMP = 60.0;  // Below this temp, fans off
const float MAX_TEMP = 90.0;  // At this temp, fans at max speed

// Pin definitions for ESP32 C3 SuperMini
static const int pinA = 7;  // GPIO7 (Encoder A)
static const int pinB = 6;  // GPIO6 (Encoder B)
#define ENCODER_SW_PIN 10     // Switch pin of rotary encoder (optional)
#define PWM_FAN_PIN 0        // PWM output pin for fan control
#define LED_BUILTIN 8        // Internal LED pin for ESP32 C3 SuperMini

// PWM settings
#define PWM_FREQUENCY 25000  // 25kHz PWM frequency (typical for PC fans)
#define PWM_CHANNEL 0
#define PWM_RESOLUTION 8     // 8-bit resolution (0-255)

// Fan control settings
#define MIN_PWM_PERCENT 0   // Minimum PWM percentage (fan starts spinning)
#define MAX_PWM_PERCENT 100  // Maximum PWM percentage
#define SPEED_STEP 2         // PWM percentage step per encoder click

// Create RotaryEncoder instance
RotaryEncoder encoder(pinA, pinB, RotaryEncoder::LatchMode::TWO03);
OneButton encButton(ENCODER_SW_PIN, true);

// Global variables
int currentPWMPercent = 50;  // Start at 50% speed
int lastEncoderPos = 0;
bool buttonPressed = false;
unsigned long lastButtonPress = 0;
const unsigned long debounceDelay = 200;

// Animation variables for rotating effect
int animationOffset = 0; // Offset for smooth animation
const int MAX_ANIMATION_OFFSET = 10; // Maximum pixel offset for animation

// Display update variables
unsigned long lastDisplayUpdate = 0;
const unsigned long DISPLAY_UPDATE_INTERVAL = 1000; // Update display every 1 second

// Function declarations
void updateDisplay();

// Helper function to center text horizontally
int getCenterX(const char* text, int centerPoint) {
  int textWidth = u8g2.getUTF8Width(text);
  return centerPoint - (textWidth / 2);
}

// Function to convert PWM percentage to 8-bit PWM value
int percentToPWM(int percent) {
  if (percent < MIN_PWM_PERCENT) percent = MIN_PWM_PERCENT;
  if (percent > MAX_PWM_PERCENT) percent = MAX_PWM_PERCENT;
  return map(percent, 0, 100, 0, 255);
}

// Function to update fan speed
void updateFanSpeed() {
  if (!autoMode) {
      // Manual mode - set fan speed based on encoder position
      int pwmValue = percentToPWM(currentPWMPercent);
      ledcWrite(PWM_CHANNEL, pwmValue);
      Serial.printf("Manual Mode: Fan Speed set to %d%% (PWM: %d)\n", currentPWMPercent, pwmValue);
      return;
  }

  // Automatic mode - use fan speed percentage received from computer
  int pwmValue = percentToPWM(autoFanSpeedPercent);
  ledcWrite(PWM_CHANNEL, pwmValue);
  
  Serial.printf("Auto Mode: Fan Speed set to %d%% (PWM: %d)\n", 
                autoFanSpeedPercent, pwmValue);
}

void click() {
    Serial.println("Button clicked");
    
    if (standbyMode) {
        // In standby mode, clicking doesn't do anything
        return;
    }
    
    if (menuMode) {
        // In menu mode, execute selected option
        if (menuSelection == 0) {
            // Back - exit menu
            menuMode = false;
            Serial.println("Exiting menu");
        } else if (menuSelection == 1) {
            // Standby - enter standby mode
            standbyMode = true;
            menuMode = false;
            
            // Store current state
            standbyAutoMode = autoMode;
            standbyFanSpeed = autoMode ? autoFanSpeedPercent : currentPWMPercent;
            
            // Turn off fans
            ledcWrite(PWM_CHANNEL, 0);
            Serial.println("Entering standby mode");
        }
    } else {
        // Normal mode - toggle between automatic and manual mode
        autoMode = !autoMode;
        if (autoMode) {
            Serial.println("Automatic mode enabled");
        } else {
            Serial.println("Manual mode enabled");
        }
    }
    
    // Force immediate display update when mode changes
    updateDisplay();
}

void longPress() {
    Serial.println("Long press detected");
    
    if (standbyMode) {
        // Resume from standby
        standbyMode = false;
        autoMode = standbyAutoMode;
        
        // Restore fan speed
        updateFanSpeed();
        Serial.println("Resuming from standby");
    } else {
        // Enter menu mode
        menuMode = !menuMode;
        menuSelection = 0; // Reset selection to "Back"
        
        if (menuMode) {
            Serial.println("Entering menu mode");
        } else {
            Serial.println("Exiting menu mode");
        }
    }
    
    updateDisplay();
}

void handleStatus() {
  String response = "Status: OK\n";
  response += "Mode: " + String(autoMode ? "Auto" : "Manual") + "\n";
  response += "CPU Temp: " + String(cpuTemp) + "°C\n";
  response += "GPU Temp: " + String(gpuTemp) + "°C\n";
  response += "Fan Speed: " + String(autoMode ? autoFanSpeedPercent : currentPWMPercent) + "%\n";
  response += "Free Heap: " + String(ESP.getFreeHeap()) + " bytes\n";
  response += "Uptime: " + String(millis() / 1000) + " seconds";
  
  server.send(200, "text/plain", response);
}

void handleTemperature() {
  if (server.hasArg("cpu") && server.hasArg("gpu")) {
    float newCpuTemp = server.arg("cpu").toFloat();
    float newGpuTemp = server.arg("gpu").toFloat();

    // Only update if we received valid temperature values
    if (newCpuTemp > 0 && newCpuTemp < 150) { // Sanity check for reasonable CPU temp
      cpuTemp = newCpuTemp;
    }
    if (newGpuTemp > 0 && newGpuTemp < 150) { // Sanity check for reasonable GPU temp
      gpuTemp = newGpuTemp;
    }

    // Update data reception tracking
    lastDataReceived = millis();
    hasReceivedData = true;

    Serial.printf("Received - CPU Temp: %.2f°C, GPU Temp: %.2f°C\n", cpuTemp, gpuTemp);

    // Send quick response to prevent client timeout
    server.send(200, "text/plain", "OK");
  } else {
    server.send(400, "text/plain", "Missing parameters");
  }
}

void handleFanSpeed() {
  if (server.hasArg("speed")) {
    int newFanSpeed = server.arg("speed").toInt();
    
    // Sanity check for reasonable fan speed percentage (0-100%)
    if (newFanSpeed >= 0 && newFanSpeed <= 100) {
      autoFanSpeedPercent = newFanSpeed;
      Serial.printf("Received fan speed: %d%%\n", autoFanSpeedPercent);
      
      // Update data reception tracking
      lastDataReceived = millis();
      hasReceivedData = true;
      
      // Update fan speed if in automatic mode
      if (autoMode) {
        updateFanSpeed();
      }
      
      server.send(200, "text/plain", "OK");
    } else {
      server.send(400, "text/plain", "Invalid speed value (0-100)");
    }
  } else {
    server.send(400, "text/plain", "Missing speed parameter");
  }
}

void setup() {
  Serial.begin(115200);
  while (!Serial) {
    ;
  }
  
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  
  Serial.println("PWM Fan Controller with Rotary Encoder");
  
  // Initialize OLED display
  Serial.println("Initializing OLED display...");
  u8g2.begin();
  
  // Initialize encoder pins
  pinMode(pinA, INPUT_PULLUP);
  pinMode(pinB, INPUT_PULLUP);
  pinMode(ENCODER_SW_PIN, INPUT_PULLUP);
  
  // Setup PWM for fan control
  ledcSetup(PWM_CHANNEL, PWM_FREQUENCY, PWM_RESOLUTION);
  ledcAttachPin(PWM_FAN_PIN, PWM_CHANNEL);
  
  // Initialize fan speed
  updateFanSpeed();

  encButton.attachClick(click);
  encButton.attachLongPressStop(longPress);

  // Show initial display (auto mode) while WiFi connects
  updateDisplay();

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi...");
  bool wifiBlinkState = false;
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
    
    // Blink WiFi icon - show display alternating with and without WiFi icon
    u8g2.clearBuffer();
    u8g2.setFontMode(1);
    u8g2.setBitmapMode(1);
    
    // Get current speed value
    int currentSpeed = autoMode ? autoFanSpeedPercent : currentPWMPercent;
    
    // Draw auto mode layout
    u8g2.setFont(u8g2_font_profont22_tr);
    char speedStr[4];
    sprintf(speedStr, "%d", currentSpeed);
    int speedX = getCenterX(speedStr, 108);
    u8g2.drawStr(speedX, 29, speedStr);
    
    u8g2.drawFrame(89, 1, 38, 62);
    u8g2.drawLine(87, 1, 87, 62);
    u8g2.drawXBM(98, 36, 20, 20, image_IconAuto_bits);
    u8g2.drawLine(0, 13, 87, 13);
    
    // Blink WiFi icon
    if (wifiBlinkState) {
      u8g2.drawXBM(73, 3, 12, 8, image_IconWIFI_bits);
    }
    wifiBlinkState = !wifiBlinkState;
    
    // Draw status icons (show alert since no WiFi yet)
    u8g2.drawXBM(17, 3, 9, 8, image_AlertIcon_bits);
    
    // Draw CPU/GPU sections
    u8g2.drawXBM(3, 20, 18, 16, image_IconCPU_bits);
    u8g2.drawXBM(3, 40, 18, 16, image_IconGPU_bits);
    
    u8g2.setFont(u8g2_font_profont15_tr);
    u8g2.drawStr(24, 33, "CPU");
    u8g2.drawStr(24, 53, "GPU");
    
    u8g2.setFont(u8g2_font_profont17_tr);
    char tempStr[4];
    sprintf(tempStr, "%.0f", cpuTemp);
    int cpuTempX = getCenterX(tempStr, 60);
    u8g2.drawStr(cpuTempX, 33, tempStr);
    
    sprintf(tempStr, "%.0f", gpuTemp);
    int gpuTempX = getCenterX(tempStr, 60);
    u8g2.drawStr(gpuTempX, 53, tempStr);
    
    u8g2.setFont(u8g2_font_profont12_tr);
    u8g2.drawStr(74, 33, "°C");
    u8g2.drawStr(74, 53, "°C");
    
    u8g2.sendBuffer();
  }
  Serial.println("\nConnected!");
  Serial.print("ESP IP Address: ");
  Serial.println(WiFi.localIP());

  server.on("/status", HTTP_GET, handleStatus);
  server.on("/temp", HTTP_POST, handleTemperature);
  server.on("/fanspeed", HTTP_POST, handleFanSpeed);
  server.begin();
  Serial.println("HTTP server started.");
  
  // Turn on LED to indicate server is ready
  digitalWrite(LED_BUILTIN, HIGH);
  
  Serial.println("Setup complete!");
  Serial.println("Rotate encoder to change fan speed");
  Serial.println("Press button to toggle between automatic and manual mode");
  
  // Show final display with WiFi connected
  updateDisplay();
}



void loop() {
  // Check encoder position
  encButton.tick();
  encoder.tick();
  int newPos = encoder.getPosition();
  
  if (newPos != lastEncoderPos) {
    int direction = (newPos > lastEncoderPos) ? 1 : -1;
    
    if (standbyMode) {
      // In standby mode, encoder does nothing
    } else if (menuMode) {
      // In menu mode, navigate through menu options
      menuSelection += direction;
      if (menuSelection < 0) menuSelection = 1; // Wrap to last option
      if (menuSelection > 1) menuSelection = 0; // Wrap to first option
      Serial.printf("Menu selection: %d\n", menuSelection);
      updateDisplay();
    } else if (!autoMode) {
      // Manual mode - adjust fan speed
      int step = SPEED_STEP;
      
      Serial.println("Encoder moved: " + String(direction > 0 ? "Clockwise" : "Counterclockwise"));
      
      // Check if button is pressed for fine adjustment
      if (digitalRead(ENCODER_SW_PIN) == LOW) {
        step = 2; // Fine adjustment: 2% steps
      }
      
      currentPWMPercent += (direction * step);
      
      // Constrain PWM percentage
      if (currentPWMPercent < MIN_PWM_PERCENT) {
        currentPWMPercent = MIN_PWM_PERCENT;
      }
      if (currentPWMPercent > MAX_PWM_PERCENT) {
        currentPWMPercent = MAX_PWM_PERCENT;
      }
      
      // Add animation effect
      animationOffset = direction * MAX_ANIMATION_OFFSET;
      
      updateFanSpeed();
      updateDisplay(); // Update display when fan speed changes
    }
    
    lastEncoderPos = newPos;
  }
  
  // Update display periodically
  if (millis() - lastDisplayUpdate > DISPLAY_UPDATE_INTERVAL) {
    updateDisplay();
    lastDisplayUpdate = millis();
  }
  
  server.handleClient();
  
  delay(10); // Small delay to prevent excessive polling
}

// Function to update OLED display
void updateDisplay() {
  u8g2.clearBuffer();
  
  if (standbyMode) {
    // Show empty screen in standby mode
    u8g2.sendBuffer();
    return;
  }
  
  if (menuMode) {
    // Show menu
    u8g2.setFont(u8g2_font_7x14_tf);
    u8g2.drawStr(0, 15, "Menu");
    
    // Show IP address
    u8g2.setFont(u8g2_font_6x10_tf);
    String ipStr = "IP: " + WiFi.localIP().toString();
    u8g2.drawStr(0, 30, ipStr.c_str());
    
    // Menu options
    u8g2.setFont(u8g2_font_7x14_tf);
    
    // Back option
    if (menuSelection == 0) {
      u8g2.drawStr(0, 45, "> Back");
    } else {
      u8g2.drawStr(0, 45, "  Back");
    }
    
    // Standby option
    if (menuSelection == 1) {
      u8g2.drawStr(0, 60, "> Standby");
    } else {
      u8g2.drawStr(0, 60, "  Standby");
    }
    
    u8g2.sendBuffer();
    return;
  }
  
  // Normal display mode with new graphics
  u8g2.setFontMode(1);
  u8g2.setBitmapMode(1);
  
  // Get current speed value
  int currentSpeed = autoMode ? autoFanSpeedPercent : currentPWMPercent;
  
  if (autoMode) {    
    // Draw speed value
    u8g2.setFont(u8g2_font_profont22_tr);
    char speedStr[4];
    sprintf(speedStr, "%d", currentSpeed);
    int speedX = getCenterX(speedStr, 108);
    u8g2.drawStr(speedX, 29, speedStr);
    
    // Draw frame around auto section
    u8g2.drawFrame(89, 1, 38, 62);
    u8g2.drawLine(87, 1, 87, 62);
    
    // Draw auto icon
    u8g2.drawXBM(98, 36, 20, 20, image_IconAuto_bits);
    
    // Draw header line (shorter for auto mode)
    u8g2.drawLine(0, 13, 87, 13);
    
    // WiFi icon (adjusted position for auto mode)
    if (WiFi.status() == WL_CONNECTED) {
      u8g2.drawXBM(73, 3, 12, 8, image_IconWIFI_bits);
    }
    
  } else {
    // Draw circular speed indicator 
    u8g2.drawEllipse(142, 32, 55, 60);
    u8g2.drawEllipse(145, 32, 55, 60);
    
    // Calculate upper and lower values for rotation effect
    int upperValue = currentSpeed + SPEED_STEP;
    int lowerValue = currentSpeed - SPEED_STEP;
    
    // Constrain values to valid range
    if (upperValue > 100) upperValue = 100;
    if (lowerValue < 0) lowerValue = 0;
    
    // Draw speed values with rotation effect
    char speedStr[4];
    
    // Lower value at top
    if (currentSpeed > 0) {
      u8g2.setFont(u8g2_font_profont15_tr);
      sprintf(speedStr, "%d", lowerValue);
      u8g2.drawStr(110, 12, speedStr);
    }
    
    // Current speed in center
    u8g2.setFont(u8g2_font_profont22_tr);
    sprintf(speedStr, "%d", currentSpeed);
    u8g2.drawStr(93, 39, speedStr);
    
    // Upper value at bottom
    if (currentSpeed < 100) {
      u8g2.setFont(u8g2_font_profont15_tr);
      sprintf(speedStr, "%d", upperValue);
      u8g2.drawStr(110, 59, speedStr);
    }
    
    // Draw header line (longer for manual mode)
    u8g2.drawLine(0, 13, 89, 13);
    
    // WiFi icon (adjusted position for manual mode)
    if (WiFi.status() == WL_CONNECTED) {
      u8g2.drawXBM(79, 3, 12, 8, image_IconWIFI_bits);
    }
    
    // Draw diagonal connecting lines
    u8g2.drawLine(95, 15, 126, 21);
    u8g2.drawLine(96, 49, 126, 42);
  }
  
  // Common elements for both modes
  
  // Sync/Alert icon (left side of header)
  bool dataIsRecent = hasReceivedData && (millis() - lastDataReceived < DATA_TIMEOUT);
  if (dataIsRecent) {
    // Show sync icon when data is recent
    u8g2.drawXBM(3, 3, 11, 8, image_SyncIcon_bits);
  } else {
    // Show alert icon when no recent data or error
    u8g2.drawXBM(17, 3, 9, 8, image_AlertIcon_bits);
  }
  
  // Draw CPU and GPU sections
  u8g2.drawXBM(3, 20, 18, 16, image_IconCPU_bits);
  u8g2.drawXBM(3, 40, 18, 16, image_IconGPU_bits);
  
  // Draw CPU and GPU labels
  u8g2.setFont(u8g2_font_profont15_tr);
  u8g2.drawStr(24, 33, "CPU");
  u8g2.drawStr(24, 53, "GPU");
  
  // Draw temperature values
  u8g2.setFont(u8g2_font_profont17_tr);
  char tempStr[4];
  sprintf(tempStr, "%.0f", cpuTemp);
  int cpuTempX = getCenterX(tempStr, 60);
  u8g2.drawStr(cpuTempX, 33, tempStr);
  
  sprintf(tempStr, "%.0f", gpuTemp);
  int gpuTempX = getCenterX(tempStr, 60);
  u8g2.drawStr(gpuTempX, 53, tempStr);
  
  // Draw degree symbols
  u8g2.setFont(u8g2_font_profont12_tr);
  u8g2.drawStr(74, 33, "°C");
  u8g2.drawStr(74, 53, "°C");
  
  u8g2.sendBuffer();
}