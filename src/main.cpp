#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <time.h>
#include <Wire.h>
#include <Arduino.h>
#include <LiquidCrystal_I2C.h>

// Estrutura das corrotinas:
struct Coroutine {
    int state;
};

// Macros das corrotinas:
#define COROUTINE_BEGIN(co) switch((co)->state) { case 0:
#define COROUTINE_YIELD(co) do { (co)->state = __LINE__; return; case __LINE__:; } while(0)
#define COROUTINE_END(co) } (co)->state = 0

// Constantes de jogo:
#define PLAYER_O 1
#define PLAYER_X 2
#define DISPLAY_WIDTH 72

// Definição da pinagem GPIO:
const int LED_ROWS[3] = {14, 27, 26};
const int LED_COLS[3] = {32, 33, 25};
const int START_BUTTON = 23;
const int PLAY_BUTTONS[3] = {4, 16, 17};
const int TIME_SWITCHES[3] = {13, 18, 19};

// Configuração I2C do display LCD:
const int LCD_ADDRESS = 0x27;
const int LCD_COLS = 16;
const int LCD_ROWS = 2;
const int SDA_PIN = 21;
const int SCL_PIN = 22;

// Inicialização I2C do display LCD:
LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLS, LCD_ROWS);

// Variáveis de estado do display LCD:
static const unsigned long LCD_UPDATE_INTERVAL = 500;
static unsigned long lastLCDUpdate = 0;
static bool forceUpdate = false;
static String pendingMessage = "";
static String lastDisplayedMessage = "";

// Variáveis de estado dos LEDs:
static char ledGrid[9];
static int currentLED = 0;
static unsigned long ledLastUpdate = 0;
static const unsigned long LED_MULTIPLEX_DELAY = 1;

// Variáveis de estado do cronômetro:
static int maxTime = 120;
static int remainingTime = 120;
static unsigned long lastTick = 0;
static int timeActive = 0;
static int current_draws = 0;
static int current_time = 180;

// Variáveis de estado do jogo:
static char grid[9];
static char turnPlayer = 'X';
static char humanPlayer = 'O';
static int emptySpaces = 9;
static int drawCount = 0;
static int gameOver = 0;
static int gameOn = 0;
static int inputRow = -1;
static int inputCol = -1;
static int waitingForColumn = 0;
static String currentMessage = "";

// Variáveis de 'deboucing' dos botões:
static unsigned long lastButtonPress = 0;
static const unsigned long debounceDelay = 200;

void update_display(int* draws, int* time, const char* message) {
    if (draws != NULL) current_draws = *draws;
    if (time != NULL) current_time = *time;
    if (message != NULL) {
        pendingMessage = String(message);
        if (pendingMessage != lastDisplayedMessage) {
            forceUpdate = true;
        }
    }

    unsigned long currentTime = millis();
    if (!forceUpdate && (currentTime - lastLCDUpdate < LCD_UPDATE_INTERVAL)) {
        return;
    }

    if (!forceUpdate && pendingMessage == lastDisplayedMessage) {
        return;
    }

    lastLCDUpdate = currentTime;
    forceUpdate = false;
    
    if (pendingMessage.length() > 0) {
        currentMessage = pendingMessage;
        lastDisplayedMessage = pendingMessage;
        pendingMessage = "";
    }

    lcd.clear();
    
    lcd.setCursor(0, 0);
    lcd.print("VLH:" + String(current_draws));
    
    String timeStr = "TMP:" + String(current_time);
    int timePos = 16 - timeStr.length();
    if (timePos < 0) timePos = 0;
    
    lcd.setCursor(timePos, 0);
    lcd.print(timeStr);
    
    lcd.setCursor(0, 1);
    int msgLen = currentMessage.length();
    if (msgLen > 16) {
        lcd.print(currentMessage.substring(0, 16));
    } else {
        int padding = (16 - msgLen) / 2;
        for (int i = 0; i < padding; i++) {
            lcd.print(" ");
        }
        lcd.print(currentMessage);
    }
    
    Serial.println("LCD Display Updated:");
    Serial.println("Line 1: D:" + String(current_draws) + " | T:" + String(current_time));
    Serial.println("Line 2: " + currentMessage);
}

void force_display_update(int* draws, int* time, const char* message) {
    forceUpdate = true;
    update_display(draws, time, message);
}

void display_init(int time) {
    Wire.begin(SDA_PIN, SCL_PIN);
    lcd.init();
    lcd.backlight();

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("-- Sometimes --");
    lcd.setCursor(0, 1);
    lcd.print("Inicializando...");

    delay(3000);
    
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Por");
    lcd.setCursor(0, 1);
    lcd.print("Adrian Matheus");

    delay(2000);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Por");
    lcd.setCursor(0, 1);
    lcd.print("Gabriel Pereira");

    delay(2000);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Por");
    lcd.setCursor(0, 1);
    lcd.print("Rafael Morais");

    delay(2000);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Sometimes - It's");
    lcd.setCursor(0, 1);
    lcd.print("about NOT losing");
    
    Serial.println("LCD Display initialized");
}

void gpio_init(void) {
    Serial.println("Initializing GPIO...");
    
    for (int i = 0; i < 3; i++) {
        pinMode(LED_ROWS[i], OUTPUT);
        pinMode(LED_COLS[i], OUTPUT);
        digitalWrite(LED_ROWS[i], LOW);
        digitalWrite(LED_COLS[i], LOW);
    }
    
    for (int i = 0; i < 3; i++) {
        pinMode(PLAY_BUTTONS[i], INPUT_PULLDOWN);
    }
    
    for (int i = 0; i < 3; i++) {
        pinMode(TIME_SWITCHES[i], INPUT_PULLDOWN);
        Serial.println("Switch " + String(i) + " pin " + String(TIME_SWITCHES[i]) + " initialized with pulldown");
    }
    
    pinMode(START_BUTTON, INPUT_PULLDOWN);
    Serial.println("GPIO initialized");
    
    Serial.println("Initial switch test:");
    for (int i = 0; i < 3; i++) {
        int state = digitalRead(TIME_SWITCHES[i]);
        Serial.println("Switch " + String(i) + ": " + String(state));
    }
}

int gpio_game_start() {
    return digitalRead(START_BUTTON) == HIGH ? 1 : 0;
}

void gpio_clear_all_leds(void) {
    for (int i = 0; i < 3; i++) {
        digitalWrite(LED_ROWS[i], LOW);
        digitalWrite(LED_COLS[i], LOW);
    }
}

void gpio_activate_led(int index, int player) {
    if (index < 0 || index >= 9) return;

    int row = index / 3;
    int col = index % 3;

    Serial.println("Activating LED at index " + String(index) + ", row " + String(row) + ", col " + String(col) + ", player " + String(player));

    for (int r = 0; r < 3; r++) {
        pinMode(LED_ROWS[r], INPUT);
        digitalWrite(LED_ROWS[r], LOW);
    }
    for (int c = 0; c < 3; c++) {
        pinMode(LED_COLS[c], INPUT);
        digitalWrite(LED_COLS[c], LOW);
    }

    delayMicroseconds(10);

    if (player == PLAYER_X) {
        pinMode(LED_ROWS[row], OUTPUT);
        digitalWrite(LED_ROWS[row], HIGH);
        pinMode(LED_COLS[col], OUTPUT);
        digitalWrite(LED_COLS[col], LOW);
        Serial.println("X LED: Row " + String(row) + " HIGH, Col " + String(col) + " LOW");
    } else if (player == PLAYER_O) {
        pinMode(LED_ROWS[row], OUTPUT);
        digitalWrite(LED_ROWS[row], LOW);
        pinMode(LED_COLS[col], OUTPUT);
        digitalWrite(LED_COLS[col], HIGH);
        Serial.println("O LED: Row " + String(row) + " LOW, Col " + String(col) + " HIGH");
    }
}

int gpio_read_switch_combination(void) {
    int value = 0;
    for (int i = 0; i < 3; i++) {
        if (digitalRead(TIME_SWITCHES[i]) == HIGH) {
            value |= (1 << i);
        }
    }
    return value;
}

int gpio_buttons_input(void) {
    unsigned long currentTime = millis();
    if (currentTime - lastButtonPress < debounceDelay) {
        return -1;
    }
    
    for (int i = 0; i < 3; i++) {
        if (digitalRead(PLAY_BUTTONS[i]) == HIGH) {
            delay(25);
            if (digitalRead(PLAY_BUTTONS[i]) == HIGH) {
                lastButtonPress = currentTime;
                Serial.println("Button pressed: " + String(i));
                return i;
            }
        }
    }
    return -1;
}

void clear_leds(void) {
    for (int i = 0; i < 9; i++) {
        ledGrid[i] = ' ';
    }
    gpio_clear_all_leds();
}

void set_led_state(int index, char player) {
    if (index >= 0 && index < 9) {
        ledGrid[index] = player;
        Serial.println("LED set at position " + String(index) + " for player " + String(player));
    }
}

void clearGrid(char grid[9]) {
    for (int i = 0; i < 9; i++) {
        grid[i] = ' ';
    }
}

char switchPlayer(char player) {
    return (player == 'X') ? 'O' : 'X';
}

int check_winner(char player, char grid[9]) {
    return (
        (grid[0] == player && grid[4] == player && grid[8] == player) || 
        (grid[2] == player && grid[4] == player && grid[6] == player) ||
        (grid[0] == player && grid[1] == player && grid[2] == player) ||
        (grid[3] == player && grid[4] == player && grid[5] == player) ||
        (grid[6] == player && grid[7] == player && grid[8] == player) ||
        (grid[0] == player && grid[3] == player && grid[6] == player) ||
        (grid[1] == player && grid[4] == player && grid[7] == player) ||
        (grid[2] == player && grid[5] == player && grid[8] == player)
    );
}

char switch_player(char player)
{
	if (player == 'X') {
		return 'O';
	} else {
		return 'X';
	}
}

/**
 * @brief Get the indexes of all empty spaces
 * 
 * @param grid 
 * @param indexes Array containing indexes
 */
void get_empty_spaces(char grid[9], int indexes[9])
{
	int count = 0;
	for (int i = 0; i < 9; i++)
	{
		if (grid[i] == ' ') {
			indexes[count] = i;
			count++;
		}
	}
}

int minimax(char grid[9], int depth, char player, bool maximizing) {
    if (check_winner('X', grid)) {
        return 10 - depth;
    }
    if (check_winner('O', grid)) {
        return depth - 10;
    }
    if (depth >= 9) {
        return 0;
    }

    int indexes[9];
    int emptyCount = 0;
    
    for (int i = 0; i < 9; i++) {
        if (grid[i] == ' ') {
            indexes[emptyCount] = i;
            emptyCount++;
        }
    }

    if (maximizing) {
        int maxEval = -1000;
        for (int i = 0; i < emptyCount; i++) {
            grid[indexes[i]] = 'X';
            int eval = minimax(grid, depth + 1, 'O', false);
            grid[indexes[i]] = ' ';
            maxEval = max(maxEval, eval);
        }
        return maxEval;
    } else {
        int minEval = 1000;
        for (int i = 0; i < emptyCount; i++) {
            grid[indexes[i]] = 'O';
            int eval = minimax(grid, depth + 1, 'X', true);
            grid[indexes[i]] = ' ';
            minEval = min(minEval, eval);
        }
        return minEval;
    }
}

int impossible_ai(char grid[9], char player, int emptySpaces) {
    Serial.println("AI calculating best move...");
    
    int bestScore = -1000;
    int bestMove = -1;
    int indexes[9];
    int emptyCount = 0;
    
    for (int i = 0; i < 9; i++) {
        if (grid[i] == ' ') {
            indexes[emptyCount] = i;
            emptyCount++;
        }
    }
    
    if (emptySpaces == 9) {
        int firstMoves[] = {4, 0, 2, 6, 8};
        return firstMoves[random(5)];
    }
    
    for (int i = 0; i < emptyCount; i++) {
        int moveIndex = indexes[i];
        
        grid[moveIndex] = player;
        
        int score = minimax(grid, 0, (player == 'X') ? 'O' : 'X', (player == 'O'));
        
        grid[moveIndex] = ' ';
        
        Serial.println("Move " + String(moveIndex) + " score: " + String(score));
        
        if (score > bestScore) {
            bestScore = score;
            bestMove = moveIndex;
        }
    }
    
    Serial.println("AI chooses position: " + String(bestMove) + " with score: " + String(bestScore));
    return bestMove;
}

void reset_timer(void) {
    remainingTime = maxTime;
    current_time = maxTime;
    timeActive = 0;
    lastTick = millis();
    Serial.println("Timer reset to: " + String(remainingTime) + " seconds");
    force_display_update(NULL, &current_time, NULL);
}

int get_remaining_time(void) {
    return remainingTime;
}

void set_timer_active(int active) {
    timeActive = active;
    if (active) {
        lastTick = millis();
        Serial.println("Timer activated with " + String(remainingTime) + " seconds remaining");
    } else {
        Serial.println("Timer deactivated");
    }
}

void update_timer_limit_from_switches(void) {
    int switchValue = gpio_read_switch_combination();
    Serial.println("Raw switch combination value: " + String(switchValue));
    
    for (int i = 0; i < 3; i++) {
        int state = digitalRead(TIME_SWITCHES[i]);
        Serial.println("Switch " + String(i) + " (Pin " + String(TIME_SWITCHES[i]) + "): " + String(state));
    }
    
    switch (switchValue) {
        case 0:
            maxTime = 180;
            break;
        case 1:
            maxTime = 150;
            break;
        case 2:  
            maxTime = 120;
            break;
        case 3:
            maxTime = 90;
            break;
        case 4:
            maxTime = 60;
            break;
        case 5:
            maxTime = 45;
            break;
        case 6:
            maxTime = 30;
            break;
        case 7:
            maxTime = 10;
            break;
        default:
            maxTime = 180;
            break;
    }
    
    remainingTime = maxTime;
    current_time = maxTime;
    Serial.println("Timer set to: " + String(maxTime) + " seconds based on switch combination " + String(switchValue));
    
    force_display_update(NULL, &current_time, NULL);
}

void start_new_game(void) {
    Serial.println("Starting new game...");
    clear_leds();
    clearGrid(grid);
    turnPlayer = 'X';
    currentMessage = "Novo Jogo!";
    emptySpaces = 9;
    gameOver = 0;
    drawCount = 0;
    inputRow = -1;
    inputCol = -1;
    waitingForColumn = 0;
    update_timer_limit_from_switches();
    reset_timer();
    force_display_update(&drawCount, &current_time, currentMessage.c_str());
}

int is_game_over(void) {
    return gameOver;
}

void run_stop_game(int onOff) {
    int previous = gameOn;
    gameOn = onOff;
    if (gameOn != previous) {
        if (gameOn == 1) {
            Serial.println("Game started!");
            start_new_game();
        } else {
            Serial.println("Game stopped!");
            set_timer_active(0);
        }
    }
}

void timer_coroutine(Coroutine *co) {
    unsigned long currentTime;
    
    COROUTINE_BEGIN(co);

    while (1) {
        if (!timeActive || !gameOn) {
            COROUTINE_YIELD(co);
            continue;
        }

        currentTime = millis();
        if (currentTime - lastTick >= 2000) {
            lastTick = currentTime;
            remainingTime -= 2;
            if (remainingTime < 0) remainingTime = 0;
            current_time = remainingTime;
            
            update_display(NULL, &current_time, NULL);
            
            Serial.println("Timer tick: " + String(remainingTime) + " seconds remaining (decreased by 2)");

            if (remainingTime <= 0) {
                timeActive = 0;
                remainingTime = 0;
                current_time = 0;
                Serial.println("Timer expired!");
                force_display_update(NULL, &current_time, "O Tempo Acabou!");
            }
        }

        COROUTINE_YIELD(co);
    }

    COROUTINE_END(co);
}

void gpio_activate_led_fast(int index, int player) {
    if (index < 0 || index >= 9) return;

    int row = index / 3;
    int col = index % 3;

    for (int r = 0; r < 3; r++) {
        digitalWrite(LED_ROWS[r], LOW);
        pinMode(LED_ROWS[r], INPUT);
    }
    for (int c = 0; c < 3; c++) {
        digitalWrite(LED_COLS[c], LOW);
        pinMode(LED_COLS[c], INPUT);
    }

    if (player == PLAYER_X) {
        pinMode(LED_ROWS[row], OUTPUT);
        pinMode(LED_COLS[col], OUTPUT);
        digitalWrite(LED_ROWS[row], HIGH);
        digitalWrite(LED_COLS[col], LOW);
    } else if (player == PLAYER_O) {
        pinMode(LED_ROWS[row], OUTPUT);
        pinMode(LED_COLS[col], OUTPUT);
        digitalWrite(LED_ROWS[row], LOW);
        digitalWrite(LED_COLS[col], HIGH);
    }
}

void gpio_clear_all_leds_fast(void) {
    for (int i = 0; i < 3; i++) {
        digitalWrite(LED_ROWS[i], LOW);
        digitalWrite(LED_COLS[i], LOW);
        pinMode(LED_ROWS[i], INPUT);
        pinMode(LED_COLS[i], INPUT);
    }
}

void leds_coroutine(Coroutine *co) {
    static int activeLEDs[9];
    static int numActiveLEDs = 0;
    static int displayIndex = 0;
    static unsigned long lastRefresh = 0;
    static unsigned long lastMicros = 0;
    const unsigned long MICRO_DELAY = 500;
    
    COROUTINE_BEGIN(co);

    while (1) {
        if (millis() - lastRefresh >= 10) {
            lastRefresh = millis();
            numActiveLEDs = 0;
            for (int i = 0; i < 9; i++) {
                if (ledGrid[i] != ' ') {
                    activeLEDs[numActiveLEDs] = i;
                    numActiveLEDs++;
                }
            }
        }
        
        if (numActiveLEDs == 0) {
            gpio_clear_all_leds_fast();
            COROUTINE_YIELD(co);
            continue;
        }
        
        if (micros() - lastMicros >= MICRO_DELAY) {
            lastMicros = micros();
            
            gpio_clear_all_leds_fast();
            
            if (displayIndex < numActiveLEDs) {
                int ledIndex = activeLEDs[displayIndex];
                if (ledGrid[ledIndex] == 'X') {
                    gpio_activate_led_fast(ledIndex, PLAYER_X);
                } else if (ledGrid[ledIndex] == 'O') {
                    gpio_activate_led_fast(ledIndex, PLAYER_O);
                }
            }
            
            displayIndex = (displayIndex + 1) % max(1, numActiveLEDs);
        }
        
        COROUTINE_YIELD(co);
    }

    COROUTINE_END(co);
}

void game_coroutine(Coroutine *co) {
    static int input, index;
    static bool timerStartedForTurn = false;
    static unsigned long lastStartPress = 0;
    static unsigned long delayStart = 0;
    static int delayState = 0;
    static unsigned long currentTime;
    static int moveRow, moveCol;
    const unsigned long startButtonDebounce = 500;
    
    COROUTINE_BEGIN(co);

    while (1) {
        if (gpio_game_start()) {
            currentTime = millis();
            if (currentTime - lastStartPress > startButtonDebounce) {
                lastStartPress = currentTime;
                
                delayStart = millis();
                delayState = 1;
                while (delayState == 1) {
                    if (millis() - delayStart >= 200) {
                        delayState = 2;
                    }
                    COROUTINE_YIELD(co);
                }
                delayState = 0;
                
                if (!gameOn) {
                    Serial.println("Starting new game from start button");
                    run_stop_game(1);
                } else {
                    Serial.println("Resetting game from start button");
                    run_stop_game(0);
                    
                    delayStart = millis();
                    delayState = 1;
                    while (delayState == 1) {
                        if (millis() - delayStart >= 500) {
                            delayState = 2;
                        }
                        COROUTINE_YIELD(co);
                    }
                    delayState = 0;
                    
                    run_stop_game(1);
                    timerStartedForTurn = false;
                }
            }
            COROUTINE_YIELD(co);
            continue;
        }
        
        if (!gameOn) {
            COROUTINE_YIELD(co);
            continue;
        }
        
        if (humanPlayer == turnPlayer) {
            if (!timerStartedForTurn) {
                set_timer_active(1);
                timerStartedForTurn = true;
                Serial.println("Timer started for human turn");
            }
            
            if (!waitingForColumn) {
                currentMessage = "Escolha a Linha";
            } else {
                currentMessage = "Escolha a Coluna";
            }
            update_display(NULL, NULL, currentMessage.c_str());
            
            if (get_remaining_time() <= 0) {
                currentMessage = "O Tempo Acabou!";
                force_display_update(NULL, NULL, currentMessage.c_str());
                
                delayStart = millis();
                delayState = 1;
                while (delayState == 1) {
                    if (millis() - delayStart >= 2000) {
                        delayState = 2;
                    }
                    COROUTINE_YIELD(co);
                }
                delayState = 0;
                
                timerStartedForTurn = false;
                run_stop_game(0);
                COROUTINE_YIELD(co);
                continue;
            }
            
            input = gpio_buttons_input();
            if (input != -1) {
                if (!waitingForColumn) {
                    inputRow = input;
                    waitingForColumn = 1;
                    Serial.println("Row selected: " + String(inputRow));
                    currentMessage = "R" + String(inputRow) + " - COL?";
                    force_display_update(NULL, NULL, currentMessage.c_str());
                } else {
                    inputCol = input;
                    waitingForColumn = 0;
                    Serial.println("Column selected: " + String(inputCol));
                    
                    int gridPos = inputRow * 3 + inputCol;
                    Serial.println("Grid position: " + String(gridPos) + " (Row " + String(inputRow) + ", Col " + String(inputCol) + ")");
                }
            } else {
                COROUTINE_YIELD(co);
                continue;
            }

            if (inputRow == -1 || inputCol == -1) {
                COROUTINE_YIELD(co);
                continue;
            }

            set_timer_active(0);
            timerStartedForTurn = false;
            
            index = inputRow * 3 + inputCol;
            
            if (index < 0 || index >= 9 || grid[index] != ' ') {
                currentMessage = "Jogada Invalida!";
                force_display_update(NULL, NULL, currentMessage.c_str());
                inputRow = -1;
                inputCol = -1;
                waitingForColumn = 0;
                
                delayStart = millis();
                delayState = 1;
                while (delayState == 1) {
                    if (millis() - delayStart >= 1000) {
                        delayState = 2;
                    }
                    COROUTINE_YIELD(co);
                }
                delayState = 0;
                
                COROUTINE_YIELD(co);
                continue;
            }
        } else {
            timerStartedForTurn = false;
            set_timer_active(0);
            
            currentMessage = "IA Pensando...";
            force_display_update(NULL, NULL, currentMessage.c_str());
            
            delayStart = millis();
            delayState = 1;
            while (delayState == 1) {
                if (millis() - delayStart >= 1000) {
                    delayState = 2;
                }
                COROUTINE_YIELD(co);
            }
            delayState = 0;
            
            index = impossible_ai(grid, turnPlayer, emptySpaces);
        }

        grid[index] = turnPlayer;
        set_led_state(index, turnPlayer);
        emptySpaces--;
        
        moveRow = index / 3;
        moveCol = index % 3;
        currentMessage = String(turnPlayer) + " -> (" + String(moveRow) + "," + String(moveCol) + ")";
        force_display_update(NULL, NULL, currentMessage.c_str());
        
        delayStart = millis();
        delayState = 1;
        while (delayState == 1) {
            if (millis() - delayStart >= 1500) {
                delayState = 2;
            }
            COROUTINE_YIELD(co);
        }
        delayState = 0;
        
        inputRow = -1;
        inputCol = -1;
        waitingForColumn = 0;
        timerStartedForTurn = false;
        
        if (check_winner('X', grid) == 1) {
            currentMessage = "Voce Perdeu!";
            force_display_update(NULL, NULL, currentMessage.c_str());
            
            delayStart = millis();
            delayState = 1;
            while (delayState == 1) {
                if (millis() - delayStart >= 3000) {
                    delayState = 2;
                }
                COROUTINE_YIELD(co);
            }
            delayState = 0;
            
            run_stop_game(0);
        } else if (check_winner('O', grid) == 1) {
            currentMessage = "Voce Venceu!";
            force_display_update(NULL, NULL, currentMessage.c_str());
            
            delayStart = millis();
            delayState = 1;
            while (delayState == 1) {
                if (millis() - delayStart >= 3000) {
                    delayState = 2;
                }
                COROUTINE_YIELD(co);
            }
            delayState = 0;
            
            run_stop_game(0);
        } else if (emptySpaces == 0) {
            currentMessage = "VELHA!";
            force_display_update(NULL, NULL, currentMessage.c_str());
            drawCount++;
            gameOver = 1;
            
            delayStart = millis();
            delayState = 1;
            while (delayState == 1) {
                if (millis() - delayStart >= 3000) {
                    delayState = 2;
                }
                COROUTINE_YIELD(co);
            }
            delayState = 0;
            
            if (drawCount >= 5) {
                lcd.clear();
                lcd.setCursor(4, 0);
                lcd.print("5 VELHAS!");
                lcd.setCursor(0, 1);
                lcd.print("Voce Nao Perdeu!");
                
                delayStart = millis();
                delayState = 1;
                while (delayState == 1) {
                    if (millis() - delayStart >= 3000) {
                        delayState = 2;
                    }
                    COROUTINE_YIELD(co);
                }
                delayState = 0;
                
                drawCount = 0;
                run_stop_game(0);
            } else {
                force_display_update(&drawCount, NULL, "Proximo Round!");
                
                delayStart = millis();
                delayState = 1;
                while (delayState == 1) {
                    if (millis() - delayStart >= 3000) {
                        delayState = 2;
                    }
                    COROUTINE_YIELD(co);
                }
                delayState = 0;
                
                clear_leds();
                clearGrid(grid);
                turnPlayer = 'X';
                emptySpaces = 9;
                gameOver = 0;
                inputRow = -1;
                inputCol = -1;
                waitingForColumn = 0;
                reset_timer();
            }
        } else {
            turnPlayer = switchPlayer(turnPlayer);
        }
        
        COROUTINE_YIELD(co);
    }

    COROUTINE_END(co);
}

void setup() {
    Serial.begin(921600);
    Serial.println("ESP32 Tic-Tac-Toe Starting...");
    
    randomSeed(analogRead(0));
    
    gpio_init();
    
    display_init(120);

    for(int i = 0; i< 9; i++){
        gpio_activate_led(i, 1);
        delay(100);
        gpio_activate_led(i,2);
        delay(100);
    }
    
    Serial.println("Tic-Tac-Toe on ESP32 started!");
    
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Press START");
    lcd.setCursor(0, 1);
    lcd.print("to begin...");
    
    Serial.println("Press start button to begin...");
    
    currentMessage = "Aperte START.";
    force_display_update(&current_draws, &current_time, currentMessage.c_str());
}

void loop() {
    static Coroutine gameCo = {0};
    static Coroutine timerCo = {0};
    static Coroutine ledsCo = {0};
    
    game_coroutine(&gameCo);
    timer_coroutine(&timerCo);
    leds_coroutine(&ledsCo);
}