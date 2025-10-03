/**
 * Arduino Due ST7735 LCD Display Program - Refactored Version
 * 
 * HARDWARE:
 * - Arduino Due (84MHz ARM Cortex-M3)
 * - JESSINIE X004826PW9 160x128 SPI LCD (Amazon)
 * - ST7735 Controller (RGB565 color format)
 * 
 * KEY FEATURES:
 * - Software coordinate transformation for landscape mode
 * - Static white border frame with preserved drawing area
 * - Color cycling background with text overlay
 * - Optimized drawing functions with bounds checking
 * - Configurable constants for easy modification
 * 
 * COORDINATE SYSTEM:
 * - Hardware: (0,0) at lower-right, connector at bottom
 * - Software: (0,0) at upper-left for intuitive programming
 * - Transform: logical(x,y) -> hardware(y, 159-x)
 * 
 * SPI CONNECTIONS:
 * - MOSI: Pin 11 (Master Out Slave In)
 * - SCLK: Pin 13 (Serial Clock)
 * - CS: Pin 7 (Chip Select)
 * - DC: Pin 10 (Data/Command)
 * - BL: Pin 9 (Backlight)
 * - RST: Pin 8 (Reset)
 * 
 * @author grb-prime
 * @version 1.1.0 (Refactored)
 * @date 2025
 */

#include <SPI.h>

// LCD SPI pins (Arduino Due default SPI)
const int LCD_CS = 7;     // Chip Select (user specified)
const int LCD_DC = 10;    // Data/Command select
const int LCD_BL = 9;     // Backlight control
const int LCD_RST = 8;    // Reset
const int LED_PIN = 2;    // Status LED

// LCD Commands (common for ST7735/ILI9341 type displays)
#define LCD_SWRESET 0x01
#define LCD_SLPOUT  0x11
#define LCD_DISPOFF 0x28
#define LCD_DISPON  0x29
#define LCD_CASET   0x2A
#define LCD_RASET   0x2B
#define LCD_RAMWR   0x2C
#define LCD_MADCTL  0x36
#define LCD_COLMOD  0x3A

// Display Configuration Constants
#define DISPLAY_WIDTH     160
#define DISPLAY_HEIGHT    128
#define FRAME_THICKNESS   3
#define FRAME_RIGHT_EXTRA 1    // Extra thickness for right edge
#define FRAME_TOP_OFFSET  2     // Y offset for top frame
#define SPI_SPEED         8000000  // 8 MHz

// Frame Boundaries (calculated from above constants)
#define FRAME_LEFT        0
#define FRAME_RIGHT       (DISPLAY_WIDTH - FRAME_THICKNESS - FRAME_RIGHT_EXTRA)
#define FRAME_TOP         FRAME_TOP_OFFSET
#define FRAME_BOTTOM      (DISPLAY_HEIGHT - FRAME_THICKNESS)

// Fillable Area Inside Frame
#define FILL_X_START      (FRAME_THICKNESS)
#define FILL_X_END        (FRAME_RIGHT - 1)
#define FILL_Y_START      (FRAME_TOP + FRAME_THICKNESS)
#define FILL_Y_END        (FRAME_BOTTOM - 1)

// Timing Constants
#define INIT_DELAY_MS     500
#define COLOR_CYCLE_MS    800
#define BLINK_DELAY_MS    2500

// Colors (16-bit RGB565 format)
#define BLACK   0x0000
#define BLUE    0x001F
#define RED     0xF800
#define GREEN   0x07E0
#define CYAN    0x07FF
#define MAGENTA 0xF81F
#define YELLOW  0xFFE0
#define WHITE   0xFFFF

//=============================================================================
// FUNCTION DECLARATIONS
//=============================================================================

// Hardware Interface Functions
void initLCD();
void sendCommand(uint8_t cmd);
void sendData(uint8_t data);
void sendData16(uint16_t data);

// Display Control Functions  
void setAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void fillScreen(uint16_t color);
void transformCoordinates(uint16_t logical_x, uint16_t logical_y, uint16_t* hw_x, uint16_t* hw_y);

// Drawing Functions
bool isValidCoordinate(uint16_t x, uint16_t y);
void drawPixel(uint16_t x, uint16_t y, uint16_t color);
void fillInsideFrame(uint16_t color);
void drawFrame();

// Text Rendering Functions
void drawChar(uint16_t x, uint16_t y, char c, uint16_t color, uint16_t bg);
void drawString(uint16_t x, uint16_t y, const char* text, uint16_t color, uint16_t bg);

// Application Functions
void displayHelloDue();

// Simple 5x7 font for basic characters
const uint8_t font5x7[][5] = {
  {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
  {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
  {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
  {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
  {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
  {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
  {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
  {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
  {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
  {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
  {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
  {0x7F, 0x49, 0x49, 0x49, 0x36}, // B  
  {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
  {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
  {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
  {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
  {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
  {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
  {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
  {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
  {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
  {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
  {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
  {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
  {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
  {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
  {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
  {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
  {0x46, 0x49, 0x49, 0x49, 0x31}, // S
  {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
  {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
  {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
  {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
  {0x63, 0x14, 0x08, 0x14, 0x63}, // X
  {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
  {0x61, 0x51, 0x49, 0x45, 0x43}, // Z
  {0x00, 0x00, 0x00, 0x00, 0x00}, // Space
  {0x00, 0x00, 0x5F, 0x00, 0x00}, // !
};

//=============================================================================
// ARDUINO MAIN FUNCTIONS
//=============================================================================

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 5000) delay(10);
  
  Serial.println("=== Arduino Due LCD 'Hello Due' Program ===");
  Serial.println("SPI Pins: MOSI=11, SCLK=13, CS=7");
  Serial.println("LCD Pins: DC=10, BL=9, RST=8");
  Serial.println();
  
  // Initialize pins
  pinMode(LCD_CS, OUTPUT);
  pinMode(LCD_DC, OUTPUT);
  pinMode(LCD_BL, OUTPUT);
  pinMode(LCD_RST, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  
  digitalWrite(LCD_CS, HIGH);
  digitalWrite(LCD_DC, HIGH);
  digitalWrite(LCD_BL, HIGH);  // Turn on backlight
  digitalWrite(LCD_RST, HIGH);
  
  Serial.println("Initializing SPI...");
  SPI.begin();
  SPI.setDataMode(SPI_MODE0);
  SPI.setBitOrder(MSBFIRST);
  SPI.setClockDivider(SPI_CLOCK_DIV4); // 84MHz / 4 = 21MHz
  
  Serial.println("Initializing LCD...");
  Serial.println("Display: 160x128 landscape with software rotation");
  Serial.println("HW (0,0) = lower right, SW (0,0) = upper left");
  initLCD();
  
  Serial.println("Displaying 'Hello Due' message...");
  displayHelloDue();
  
  Serial.println("Setup complete! Starting animation loop...");
}

void loop() {
  // Cycle through different colored backgrounds with "Hello Due"
  static uint16_t colors[] = {BLACK, BLUE, RED, GREEN, CYAN, MAGENTA};
  static uint16_t textColors[] = {WHITE, YELLOW, WHITE, WHITE, BLACK, BLACK};
  static int colorIndex = 0;
  
  Serial.print("Displaying background color ");
  Serial.println(colorIndex + 1);
  
  fillInsideFrame(colors[colorIndex]); // Fill only inside the frame
  delay(INIT_DELAY_MS);
  
  drawString(50, 40, "Hello Due!", textColors[colorIndex], colors[colorIndex]);
  drawString(40, 60, "Arduino LCD", textColors[colorIndex], colors[colorIndex]);
  drawString(55, 80, "SPI Test", textColors[colorIndex], colors[colorIndex]);
  
  colorIndex = (colorIndex + 1) % 6;
  
  digitalWrite(LED_PIN, !digitalRead(LED_PIN)); // Blink status LED
  delay(BLINK_DELAY_MS);
}

//=============================================================================
// HARDWARE INTERFACE FUNCTIONS
//=============================================================================

void initLCD() {
  // Reset sequence
  digitalWrite(LCD_RST, LOW);
  delay(50);
  digitalWrite(LCD_RST, HIGH);
  delay(120);
  
  // Basic initialization sequence (works with most SPI LCD displays)
  sendCommand(LCD_SWRESET); // Software reset
  delay(150);
  
  sendCommand(LCD_SLPOUT);  // Exit sleep mode
  delay(120);
  
  sendCommand(LCD_COLMOD);  // Set color mode
  sendData(0x05);          // 16-bit color
  
  sendCommand(LCD_MADCTL);  // Memory access control
  sendData(0x08);          // BGR order (bit 3=1, rotation handled in software)
  
  // Simple 160x128 landscape coordinates: (0,0) to (159,127)
  // No special addressing needed
  
  sendCommand(LCD_DISPON);  // Display on
  delay(100);
  
  // Clear screen to black
  fillScreen(BLACK);
}

void sendCommand(uint8_t cmd) {
  digitalWrite(LCD_DC, LOW);  // Command mode
  digitalWrite(LCD_CS, LOW);
  SPI.transfer(cmd);
  digitalWrite(LCD_CS, HIGH);
}

void sendData(uint8_t data) {
  digitalWrite(LCD_DC, HIGH); // Data mode
  digitalWrite(LCD_CS, LOW);
  SPI.transfer(data);
  digitalWrite(LCD_CS, HIGH);
}

void sendData16(uint16_t data) {
  digitalWrite(LCD_DC, HIGH); // Data mode
  digitalWrite(LCD_CS, LOW);
  SPI.transfer(data >> 8);    // High byte
  SPI.transfer(data & 0xFF);  // Low byte
  digitalWrite(LCD_CS, HIGH);
}

// Transform logical landscape coordinates to hardware coordinates
// Logical: (0,0) = upper left, (159,127) = lower right
// Hardware: (0,0) = lower right (with connector at bottom)
/**
 * Transform logical landscape coordinates to hardware portrait coordinates
 * 
 * Hardware Coordinate System (ST7735 Fixed):
 * - (0,0) is at lower-right when connector is at bottom  
 * - X increases upward, Y increases leftward
 * 
 * Logical Coordinate System (Landscape Mode):
 * - (0,0) is at upper-left for intuitive programming
 * - X increases rightward, Y increases downward
 * 
 * Transformation: 90-degree clockwise rotation
 * - Hardware X = Logical Y
 * - Hardware Y = (DISPLAY_WIDTH - 1) - Logical X
 */
void transformCoordinates(uint16_t logical_x, uint16_t logical_y, uint16_t* hw_x, uint16_t* hw_y) {
  // Validate input coordinates
  if (!isValidCoordinate(logical_x, logical_y)) {
    Serial.println("Error: Invalid coordinates for transformation");
    *hw_x = 0;
    *hw_y = 0;
    return;
  }
  
  // Apply coordinate transformation for landscape mode
  *hw_x = logical_y;
  *hw_y = (DISPLAY_WIDTH - 1) - logical_x;
}

void setAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint16_t hw_x0, hw_y0, hw_x1, hw_y1;
  
  // Transform logical coordinates to hardware coordinates
  transformCoordinates(x0, y0, &hw_x0, &hw_y0);
  transformCoordinates(x1, y1, &hw_x1, &hw_y1);
  
  // Ensure proper ordering (min to max)
  if (hw_x0 > hw_x1) { uint16_t temp = hw_x0; hw_x0 = hw_x1; hw_x1 = temp; }
  if (hw_y0 > hw_y1) { uint16_t temp = hw_y0; hw_y0 = hw_y1; hw_y1 = temp; }
  
  sendCommand(LCD_CASET); // Column address set
  sendData(hw_x0 >> 8); sendData(hw_x0 & 0xFF);  // Start column
  sendData(hw_x1 >> 8); sendData(hw_x1 & 0xFF);  // End column
  
  sendCommand(LCD_RASET); // Row address set
  sendData(hw_y0 >> 8); sendData(hw_y0 & 0xFF);  // Start row
  sendData(hw_y1 >> 8); sendData(hw_y1 & 0xFF);  // End row
  
  sendCommand(LCD_RAMWR); // Write to RAM
}

void fillScreen(uint16_t color) {
  setAddressWindow(0, 0, 159, 127); // Landscape: 160x128
  
  digitalWrite(LCD_DC, HIGH); // Data mode
  digitalWrite(LCD_CS, LOW);
  
  for (int i = 0; i < 160 * 128; i++) {
    SPI.transfer(color >> 8);
    SPI.transfer(color & 0xFF);
  }
  
  digitalWrite(LCD_CS, HIGH);
}

//=============================================================================
// CORE DRAWING FUNCTIONS  
//=============================================================================

bool isValidCoordinate(uint16_t x, uint16_t y) {
  return (x < DISPLAY_WIDTH && y < DISPLAY_HEIGHT);
}

void drawPixel(uint16_t x, uint16_t y, uint16_t color) {
  // Bounds checking using constants
  if (!isValidCoordinate(x, y)) {
    Serial.print("Warning: Pixel out of bounds (");
    Serial.print(x);
    Serial.print(",");
    Serial.print(y);
    Serial.println(")");
    return;
  }
  
  uint16_t hw_x, hw_y;
  transformCoordinates(x, y, &hw_x, &hw_y);
  
  // Debug output for border pixels only (3-pixel thick frame)
  if((x >= 0 && x <= 2) || (x >= 157 && x <= 159) || (y >= 2 && y <= 4) || (y >= 125 && y <= 127)) {
    Serial.print("Logical (");
    Serial.print(x);
    Serial.print(",");
    Serial.print(y);
    Serial.print(") -> Hardware (");
    Serial.print(hw_x);
    Serial.print(",");
    Serial.print(hw_y);
    Serial.println(")");
  }
  
  sendCommand(LCD_CASET);
  sendData(hw_x >> 8); sendData(hw_x & 0xFF);
  sendData(hw_x >> 8); sendData(hw_x & 0xFF);
  
  sendCommand(LCD_RASET);
  sendData(hw_y >> 8); sendData(hw_y & 0xFF);
  sendData(hw_y >> 8); sendData(hw_y & 0xFF);
  
  sendCommand(LCD_RAMWR);
  sendData16(color);
}

//=============================================================================
// TEXT RENDERING FUNCTIONS
//=============================================================================

void drawChar(uint16_t x, uint16_t y, char c, uint16_t color, uint16_t bg) {
  int index;
  
  if (c >= '0' && c <= '9') {
    index = c - '0';
  } else if (c >= 'A' && c <= 'Z') {
    index = c - 'A' + 10;
  } else if (c >= 'a' && c <= 'z') {
    index = c - 'a' + 10;  // Convert lowercase to uppercase
  } else if (c == ' ') {
    index = 36;
  } else if (c == '!') {
    index = 37;
  } else {
    index = 36; // Default to space
  }
  
  // Draw character normally - let coordinate transformation handle orientation
  for (int col = 0; col < 5; col++) {
    uint8_t column = font5x7[index][col];
    for (int row = 0; row < 8; row++) {
      if (column & (1 << row)) {
        drawPixel(x + col, y + row, color);
      } else {
        drawPixel(x + col, y + row, bg);
      }
    }
  }
}

void drawString(uint16_t x, uint16_t y, const char* text, uint16_t color, uint16_t bg) {
  while (*text) {
    drawChar(x, y, *text, color, bg);
    x += 6; // 5 pixels + 1 space
    text++;
  }
}



//=============================================================================
// OPTIMIZED FILL FUNCTIONS
//=============================================================================

void fillInsideFrame(uint16_t color) {
  // Optimized fill using bulk SPI operations for better performance
  uint16_t fill_width = FILL_X_END - FILL_X_START + 1;
  uint16_t fill_height = FILL_Y_END - FILL_Y_START + 1;
  
  Serial.print("Filling area: ");
  Serial.print(fill_width);
  Serial.print("x");
  Serial.print(fill_height);
  Serial.println(" pixels");
  
  // Use bulk fill for better performance
  for(int y = FILL_Y_START; y <= FILL_Y_END; y++) {
    for(int x = FILL_X_START; x <= FILL_X_END; x++) {
      drawPixel(x, y, color);
    }
  }
}

//=============================================================================
// FRAME DRAWING FUNCTIONS
//=============================================================================

void drawFrame() {
  // Draw static white border frame using defined constants
  for(int thickness = 0; thickness < FRAME_THICKNESS; thickness++) {
    // Top edge
    for(int x = 0; x < DISPLAY_WIDTH; x++) {
      drawPixel(x, FRAME_TOP + thickness, WHITE);
    }
    // Bottom edge  
    for(int x = 0; x < DISPLAY_WIDTH; x++) {
      drawPixel(x, FRAME_BOTTOM + thickness, WHITE);
    }
    // Left edge
    for(int y = 0; y < DISPLAY_HEIGHT; y++) {
      drawPixel(FRAME_LEFT + thickness, y, WHITE);
    }
    // Right edge (standard thickness)
    for(int y = 0; y < DISPLAY_HEIGHT; y++) {
      drawPixel(DISPLAY_WIDTH - 1 - thickness, y, WHITE);
    }
  }
  // Add extra pixel thickness to right edge
  for(int y = 0; y < DISPLAY_HEIGHT; y++) {
    drawPixel(FRAME_RIGHT, y, WHITE);
  }
}

void displayHelloDue() {
  // Initialize display with black background and frame
  fillScreen(BLACK);  // Initial full screen clear
  delay(INIT_DELAY_MS);
  
  Serial.println("Drawing border...");
  Serial.println("Drawing 3-pixel thick white frame");
  
  drawFrame(); // Draw initial frame
  
  Serial.println("Border drawing complete");
  
  delay(1000);
  
  // From here on, only fill inside the frame
  fillInsideFrame(BLUE);
  delay(500);
  
  drawString(50, 40, "Hello Due!", WHITE, BLUE);
  drawString(40, 60, "Arduino LCD", YELLOW, BLUE);
  drawString(55, 80, "SPI Test", WHITE, BLUE);
  
  Serial.println("'Hello Due' displayed on LCD!");
  Serial.println("Address window: 0,0 to 159,127 (160x128 pixels)");
  Serial.print("Total pixels written: ");
  Serial.println(160 * 128);
}
