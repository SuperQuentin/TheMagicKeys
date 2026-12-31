/*************************************************************************************************
* This program:
* - reads wav files from a SD card directory (one wav file per note).
* - loads the wav data samples in external RAM memory (65 Mbytes).
* - manages a simple communication protocol with the Arduino (note_on, note_off).
* - plays the notes.
* - take into account the pedal.
*
* The release of the key is managed by a linear decrease of the signal amplitude (~250 milliseconds).
* To avoid a click sound at the note start (a.k.a. attack) a linear increase of the signal 
* amplitude is added (~10 milliseconds).
*************************************************************************************************/

/*************************************************************************************************
* Includes
*************************************************************************************************/
#include <stdlib.h>
#include "daisy_seed.h"
#include "fatfs.h"
#include "common.h"
#include "play_midi_files.h"
#include "sd_card_management.h"

using namespace daisy;
using namespace daisy::seed;

/*************************************************************************************************
* Defines
*************************************************************************************************/

// Notes, samples and keys
#define MAX_NB_SIMULTANEOUS_NOTES   10      // 10 notes at 100% volume can be played without saturation.
#define WAV_ENV_START_MS            10      // Wav enveloppe for the attack in milliseconds. 
#define WAV_ENV_END_MS              250     // Wav enveloppe for the release in milliseconds.
#define WAV_LOOP_START              500     // The loops restart 500 milliseconds after the wav start. 
#define SAMPLE_RATE_HZ              44000   // Hertz
#define MAX_ATTACK_TIME             100000  // Maximum key velocity (arbitrary unit based on arduino time).
#define MIN_ATTACK_TIME             10000   // Minimum key velocity (arbitrary unit based on arduino time).
#define PEDAL_KEY_IDX               85      // We consider for convenience that the pedal key is the 86th key.
#define WAV_ENV_START_NB_SAMPLES    ((SAMPLE_RATE_HZ * WAV_ENV_START_MS) / 1000) // Conversion from ms to nb of samples
#define WAV_ENV_END_NB_SAMPLES      ((SAMPLE_RATE_HZ * WAV_ENV_END_MS) / 1000)   // Conversion from ms to nb of samples
#define WAV_LOOP_START_NB_SAMPLES   ((SAMPLE_RATE_HZ * WAV_LOOP_START) / 1000)   // Conversion from ms to nb of samples

// Message received from arduino
#define MAX_MESSAGE_SIZE 20

// Enable/Disable logs when key up or down (value: 0 or 1).
#define ENABLED_ALL_LOGS 1

// Wait or not for the uart host connection (value: 0 or 1).
#define WAIT_UART_HOST_CONNECTION_TO_START 0

// Message received from arduino
typedef enum 
{ KEY_UP_MSG, KEY_DOWN_MSG 
} e_msg_type;

// Starting modes
typedef enum 
{ STARTING_MODE_WITHOUT_DEMO, 
  STARTING_MODE_WITH_SHORT_DEMO_1, STARTING_MODE_WITH_LONG_DEMO_1, 
  STARTING_MODE_WITH_SHORT_DEMO_2, STARTING_MODE_WITH_LONG_DEMO_2
} e_starting_mode;

/*************************************************************************************************
* Variables
*************************************************************************************************/
// Define if the pedal is up or down.
static bool s_pedal_up; 

// Define if the UART must be initialized.
static bool s_initialize_uart;

// Number of sound banks on the SD card.
static uint8_t s_number_of_sound_banks;

/*************************************************************************************************
* Local functions declaration
*************************************************************************************************/
uint16_t arduino_to_piano_key_index(uint16_t key_index_arduino);
float compute_volume(uint32_t attack_time);
void display_all_sounds_data(void);
uint8_t read_current_program(void);
void write_current_program(uint8_t prog_idx);
void play_special_sound(uint8_t sound_idx);
void read_sound_bank_config(uint8_t sound_bank_idx);
void compute_bank_idx_and_starting_mode(uint8_t prog_idx, uint8_t *p_sound_bank_idx, e_starting_mode* p_starting_mode);

/*************************************************************************************************
* Functions implementation
*************************************************************************************************/

// Audio call back function
static void AudioCallback(AudioHandle::InterleavingInputBuffer in,
    AudioHandle::InterleavingOutputBuffer out,
    size_t                                size)
{
    float sig_float;
    int16_t note_sig_int16;
    float note_sig_float;
    float release_factor;
    float attack_factor;
    TSoundData *pCurSounds;
    size_t release_pos;

    // Several samples must be generated.
    for(size_t block_idx = 0; block_idx < size; block_idx += 2)
    {
        sig_float = 0.0; // Initialize the signal value.
        
        // Scan all the sounds of the g_sounds array.
        for (size_t sound_idx = 0; sound_idx < NB_SOUNDS; sound_idx++)
        {
            pCurSounds = &g_sounds[sound_idx];
            
            if (pCurSounds->playing == true) // This sound is playing.
            {
                // Compute the note signal taking into account: 
                // - the polyphony factor (10 simulatenous notes at max volume without saturation).
                // - the volume which depends on the attack time (key velocity).
                note_sig_int16 = g_sample_data[pCurSounds->cur_playing_pos] / MAX_NB_SIMULTANEOUS_NOTES;
                note_sig_float = s162f(note_sig_int16);
                note_sig_float *= pCurSounds->volume;

                // Attack
                // The attack factor avoids a tick sound at the note start.
                // It is a linear wav enveloppe applied at the note start.
                // In loop_mode, we apply this effect only for the first loop.
                if (    (pCurSounds->cur_playing_pos - pCurSounds->first_sample_pos < WAV_ENV_START_NB_SAMPLES)
                     && (pCurSounds->first_loop == true)) 
                {
                    attack_factor = (float)(pCurSounds->cur_playing_pos - pCurSounds->first_sample_pos);
                    attack_factor /= (float)WAV_ENV_START_NB_SAMPLES;
                    note_sig_float *= attack_factor;
                }

                /* Before the note end, we simulate a normal release to avoid a click sound. 
                   In loop_mode, we don't do that.
                */
                if (   (pCurSounds->last_sample_pos - pCurSounds->cur_playing_pos <= WAV_ENV_END_NB_SAMPLES)
                    && (pCurSounds->sound_end_soon == false) 
                    && (pCurSounds->loop_mode == false) )
                {
                    pCurSounds->sound_end_soon = true;
                    pCurSounds->key_up_pos     = pCurSounds->cur_playing_pos;
                    pCurSounds->pedal_up_pos   = pCurSounds->cur_playing_pos;
                }

                /* Release
                   At the end of the release the notes data are re-initialised. The release factor 
                   allows a more natural sound at key release (avoid a click sound).
                   It is a linear wav enveloppe applied at the note end. */
                if (   ((pCurSounds->key_up == true) && (s_pedal_up == true))
                    || (pCurSounds->sound_end_soon == true) )
                {
                    // Take into account the position when the pedal or the key was up
                    // depending on the time order.
                    if (pCurSounds->key_up_pos < pCurSounds->pedal_up_pos)
                    {
                        // The pedal was up after the key.
                        release_pos = pCurSounds->pedal_up_pos;
                    }
                    else
                    {
                        // The key was up after the pedal.
                        release_pos = pCurSounds->key_up_pos;
                    }

                    // For the loop_mode, we take into account the case of a loop transition during release.
                    if (   (   (pCurSounds->cur_playing_pos > release_pos) // No loop transition
                            && (pCurSounds->cur_playing_pos - release_pos >= WAV_ENV_END_NB_SAMPLES)) 
                        || (   (pCurSounds->cur_playing_pos < release_pos) // Loop transition case
                            && ((pCurSounds->last_sample_pos - release_pos + pCurSounds->cur_playing_pos - 
                                 pCurSounds->first_sample_pos - WAV_LOOP_START_NB_SAMPLES) >= WAV_ENV_END_NB_SAMPLES)) 
                       ) 
                    {
                        // End of the release or end of the note -> data re-initialisation.
                        pCurSounds->cur_playing_pos = pCurSounds->first_sample_pos;
                        pCurSounds->key_up_pos      = pCurSounds->first_sample_pos;
                        pCurSounds->pedal_up_pos    = pCurSounds->first_sample_pos;
                        pCurSounds->playing         = false;
                        pCurSounds->key_up          = false;
                        pCurSounds->sound_end_soon  = false;
                        pCurSounds->volume          = 0.0;
                        release_factor              = 0.0;
                        pCurSounds->first_loop      = true;
                    }
                    else
                    {
                        // Compute the release factor
                        release_factor = (float)(release_pos + WAV_ENV_END_NB_SAMPLES - pCurSounds->cur_playing_pos);
                        release_factor /= (float)WAV_ENV_END_NB_SAMPLES;
                    }
                    
                    note_sig_float *= release_factor;
 
                } 
                
                // Loop transition
                if (   (pCurSounds->loop_mode == true) 
                    && (pCurSounds->cur_playing_pos >= pCurSounds->last_sample_pos) )
                {
                    pCurSounds->cur_playing_pos = pCurSounds->first_sample_pos + WAV_LOOP_START_NB_SAMPLES;
                    pCurSounds->first_loop = false;

                }// if (pCurSounds->key_up
                
                // Sum all the note signals (polyphony)
                sig_float += note_sig_float;
                
                // Increment current read position (if end of note not reached).
                if (pCurSounds->cur_playing_pos < pCurSounds->last_sample_pos)
                {
                    pCurSounds->cur_playing_pos++;
                }
            } // if (pCurSounds->playing  
        } // for (size_t sound_idx
        
        // Left signal out
        out[block_idx] = sig_float;

        // Right signal out
        out[block_idx + 1] = sig_float;
    
    } // for(size_t block_idx
}

/* Initialise global variables */
void initialize_global_variables(void)
{
    s_pedal_up = true;
    s_initialize_uart = true;
    
    // We consider that fields of type bool are false when set to 0.
    memset(g_sounds, 0, sizeof(g_sounds));
    for (size_t idx = 0; idx < NB_SOUNDS; idx++)
    {
        g_sounds[idx].key_up = true;
        g_sounds[idx].volume = 0.0;
        g_sounds[idx].first_loop = true;
    }
    
    init_sd_card_mgmt_variables();
}

/* Read the button controlling the programming mode (Jumper J7) */
bool read_prog_mode_button(void)
{
    bool button_closed;

    GPIO prog_button;

    prog_button.Init(D11, GPIO::Mode::INPUT, GPIO::Pull::NOPULL);

    // Reverse logic
    button_closed = !prog_button.Read();

    return button_closed;
}

/* Configure UART */
void initialize_uart(UartHandler* p_uart)
{
    UartHandler::Config config;

    config.baudrate      = 115200;
    config.periph        = UartHandler::Config::Peripheral::USART_1;
    config.stopbits      = UartHandler::Config::StopBits::BITS_1;
    config.parity        = UartHandler::Config::Parity::NONE;
    config.mode          = UartHandler::Config::Mode::TX_RX;
    config.wordlength    = UartHandler::Config::WordLength::BITS_8;
    config.pin_config.rx = {DSY_GPIOB, 7};  // (USART_1 RX) Daisy pin 15
    config.pin_config.tx = {DSY_GPIOB, 6};  // (USART_1 TX) Daisy pin 14    

    p_uart->Init(config);
}

/* Flush UART */
void flush_uart(UartHandler* p_uart)
{
    enum UartHandler::Result result;
    uint8_t char_rec = 0;
    
    while(true)
    {
        result = p_uart->BlockingReceive(&char_rec, 1, 1); // Timeout = 1 ms
        if (result == UartHandler::Result::OK)
        {
            g_hw.PrintLine("Flush 1 character");
        } 
        else
        {
            break;
        }
    }
}

/* Wait for a message on UART */
int receive_msg_on_uart(UartHandler* p_uart, char msg_rec[MAX_MESSAGE_SIZE])
{
    enum UartHandler::Result uart_result;
    uint8_t char_rec = 0;
    uint8_t char_idx = 0;
    int result = 0;

    // Wait for the start of the message (character 'S').
    while(true) 
    {   
        uart_result = p_uart->BlockingReceive(&char_rec, 1, 0);
        if ((uart_result == UartHandler::Result::OK) && (char_rec == 'S'))
        {
            break;
        }
    }

    // Receive characters until end of message (character 0x0a).
    while(true)
    {
        uart_result = p_uart->BlockingReceive(&char_rec, 1, 1000); // Timeout = 1 sec
        if (uart_result == UartHandler::Result::OK)
        {
            msg_rec[char_idx] = char_rec;
            if (char_idx < MAX_MESSAGE_SIZE)
            {
                char_idx++;
            }
            else
            {
                g_hw.PrintLine("Error: Message received too long");
                break;
            }
        } 
        else
        {
            g_hw.PrintLine("Error during message reception. uart_result=%d", uart_result);
            break;
        }

        if (char_rec == 0x0a)
        {
            break;
        } 
    
    } // while(true)
   
    if ( (char_idx >= MAX_MESSAGE_SIZE) || (uart_result != UartHandler::Result::OK)) 
    {
        result = -1;
        s_initialize_uart = true; 
    }
    
    msg_rec[char_idx] = 0; // Null terminated string

    return result;
}

/* Analyze messages received from Arduino. */
int analyze_msg_received(char msg_rec[MAX_MESSAGE_SIZE], uint16_t *p_key_index, e_msg_type *p_msg_type, uint32_t* p_time)
{
    int result = 0;
    int result_2 = 0;
    uint8_t msg_len = strlen(msg_rec) - 2; // Remove the 2 end message characters (0x0d and 0x0a).
    char temp_str[MAX_MESSAGE_SIZE];
    int temp_int;
    uint32_t time;
    uint16_t key_index;
    
    *p_time = 0;

    if (msg_rec[0] == 'D')
    {
        // Message type
        *p_msg_type = KEY_DOWN_MSG;

        // Key index
        strncpy(temp_str, &msg_rec[2], 2);
        temp_str[2] = 0;
        result_2 = sscanf(temp_str, "%d", &temp_int);
        key_index = temp_int;
        if (result_2 != 1)
        {
            g_hw.PrintLine("Error: Problem to convert key_index received");
            result = -1;
        }
        *p_key_index = arduino_to_piano_key_index(key_index);
        
        // Attack time
        strncpy(temp_str, &msg_rec[4], msg_len - 4);
        temp_str[msg_len] = 0;
        result_2 = sscanf(temp_str, "%ld", &time);
        if (result_2 != 1)
        {
            g_hw.PrintLine("Error: Problem to convert time received");
            result = -1;
        }
        *p_time = time;
    }
    else if (msg_rec[0] == 'U')
    {
        // Message type
        *p_msg_type = KEY_UP_MSG;

        // Key index
        strncpy(temp_str, &msg_rec[2], 2);
        temp_str[2] = 0;
        result_2 = sscanf(temp_str, "%d", &temp_int);
        key_index = temp_int;
        if (result_2 != 1)
        {
            g_hw.PrintLine("Error: Problem to convert key_index received");
            result = -1;
        }
        *p_key_index = arduino_to_piano_key_index(key_index);
    }
    else
    {
        g_hw.PrintLine("Error: Unknown message received");
        result = -1;
    }

    return result;
}

/* This function manages the messages received (KEY_UP_MSG, KEY_DOWN_MSG) in normal 
   mode (aka not programming mode).
   It works in collaboration with function AudioCallback which is called in parallel. 
   Be careful, as AudioCallback is called asynchronously, the order in which variables 
   are set can matter.
*/
void manage_msg_received_in_normal_mode(uint16_t key_index, e_msg_type msg_type, uint32_t attack_time)
{
    uint16_t idx;
    
    if (key_index != PEDAL_KEY_IDX)
    {
        // A key from the keyboard has changed state.
        if (msg_type == KEY_DOWN_MSG) 
        {
            // The key is down
            float amplification = compute_volume(attack_time);

            #if (ENABLED_ALL_LOGS == 1)
                g_hw.Print("KEY_DOWN index=%d attack_time=%ld", key_index, attack_time);
                g_hw.PrintLine(" volume="FLT_FMT3, FLT_VAR3(amplification));
            #endif

            start_playing_a_note(key_index, amplification);
        } 
        else if (msg_type == KEY_UP_MSG) 
        {
            // The key is up
            #if (ENABLED_ALL_LOGS == 1)
                g_hw.PrintLine("KEY_UP index=%d", key_index);
            #endif

            stop_playing_a_note(key_index);
        }
    } 
    else // key_index == PEDAL_KEY_IDX
    {
        // The pedal has changed state.
        if (msg_type == KEY_DOWN_MSG) 
        {
            // The pedal is down
            g_hw.PrintLine("PEDAL_DOWN");
            s_pedal_up = false;
            
            // The position is reinitialised for all notes (different position for each note).
            for (idx = 0; idx < NB_KEYS; idx++)
            {
                g_sounds[NB_SPECIAL_SOUNDS + idx].pedal_up_pos = g_sounds[NB_SPECIAL_SOUNDS + idx].first_sample_pos;
            }
        } 
        else if (msg_type == KEY_UP_MSG) 
        {
            // The pedal is up
            g_hw.PrintLine("PEDAL_UP");

            // The position when the pedal is up is set for all notes (different positions for 
            // each note).
            for (idx = 0; idx < NB_KEYS; idx++)
            {
                g_sounds[NB_SPECIAL_SOUNDS + idx].pedal_up_pos = g_sounds[NB_SPECIAL_SOUNDS + idx].cur_playing_pos;
            }
            s_pedal_up = true;
        }
    }
}

/* This function manages the messages received (KEY_DOWN_MSG) in programming mode.
   It works in collaboration with function AudioCallback which is called in parallel. 
   Be careful, as AudioCallback is called asynchronously, the order in which variables 
   are set can matter.
*/
void manage_msg_received_in_programming_mode(uint16_t key_index, e_msg_type msg_type)
{
    uint8_t prog_index;
    uint8_t sound_bank_idx;
    e_starting_mode starting_mode;

    if (msg_type == KEY_DOWN_MSG) 
    {
        // Play sound "Program charging"
        g_hw.PrintLine("Play the sound program charging...");
        play_special_sound(SOUND_PROGRAM_CHARGING_IDX);

        // Compute program index and save it on SD card
        g_hw.PrintLine("Programming mode");
        prog_index = key_index % (s_number_of_sound_banks * 5);
        g_hw.PrintLine("Program index selected=%d", prog_index);
        
        g_hw.PrintLine("Writing program index on SD card...");
        write_current_program(prog_index);

        // Compute sound bank and starting mode
        compute_bank_idx_and_starting_mode(prog_index, &sound_bank_idx, &starting_mode);

        // Read sound bank configuration
        g_hw.PrintLine("Read sound bank configuration...");
        read_sound_bank_config(sound_bank_idx);

        // Build a sorted list of wav file name (one per note).
        g_hw.PrintLine("Building the list of wav files...");
        toggle_right_led();
        build_notes_wav_notes_file_name_list(sound_bank_idx);

        // Read notes wav files and load them in RAM.
        g_hw.PrintLine("Loading notes wav files in RAM...");
        toggle_right_led();
        load_notes_wav_files_in_ram(sound_bank_idx);

        // Play different midi files
        if (starting_mode == STARTING_MODE_WITH_SHORT_DEMO_1)
        {
            g_hw.PrintLine("Play some notes from midi file 1...");
            play_one_midi_file(0, 0, 0, 0, 56);
        }
        else if (starting_mode == STARTING_MODE_WITH_LONG_DEMO_1)
        {
            g_hw.PrintLine("Play midi file 1...");
            play_one_midi_file(0, 0, 0, 0, PLAY_ALL_NOTES);
        } 
        else if (starting_mode == STARTING_MODE_WITH_SHORT_DEMO_2)
        {
            g_hw.PrintLine("Play some notes from midi file 2...");
            play_one_midi_file(1, 0, 0, 230, 330);
        }
        else if (starting_mode == STARTING_MODE_WITH_LONG_DEMO_2)
        {
            g_hw.PrintLine("Play midi file 2...");
            play_one_midi_file(1, 0, 0, 1, PLAY_ALL_NOTES);
        }

        // Play sound "Piano ready"
        g_hw.PrintLine("Play the sound piano ready...");
        play_special_sound(SOUND_READY_IDX);

        // Re-initialize the UART to avoid a problem of uart reception error after programming mode.
        s_initialize_uart = true;
    }
}

/* Play a special sound */
void play_special_sound(uint8_t sound_idx)
{
    TSoundData *pCurSound = &g_sounds[sound_idx];

    pCurSound->volume          = 1.0f;
    pCurSound->cur_playing_pos = pCurSound->first_sample_pos;
    pCurSound->key_up_pos      = pCurSound->first_sample_pos;
    pCurSound->pedal_up_pos    = pCurSound->first_sample_pos;
    pCurSound->key_up          = false;
    pCurSound->sound_end_soon  = false;

    // Start the sound playing by the AudioCallback function.
    pCurSound->playing = true;
}

/* This function manages the messages received (KEY_UP_MSG, KEY_DOWN_MSG).
   It works in collaboration with function AudioCallback which is called in parallel. 
   Be careful, as AudioCallback is called asynchronously, the order in which variables 
   are set can matter.
*/
void manage_msg_received(uint16_t key_index, e_msg_type msg_type, uint32_t attack_time)
{
    toggle_right_led();

    bool programming_mode = read_prog_mode_button();

    if (programming_mode)
    {
        manage_msg_received_in_programming_mode(key_index, msg_type);
    }
    else
    {
        manage_msg_received_in_normal_mode(key_index, msg_type, attack_time);
    }
}

/*  This function executes the main forever loop of this program. 
    This function:
    - Receives messages for the Arduino.
    - Analyse messages.
    - Manage messages received.
*/
void play_notes_received_from_arduino(UartHandler* p_uart)
{
    char msg_rec[MAX_MESSAGE_SIZE];
    int result = 0;
    uint16_t key_index;
    e_msg_type msg_type;
    uint32_t attack_time;

    // Receive messages from UART
    while(true)
    {
        result = receive_msg_on_uart(p_uart, msg_rec);
        if (result == 0)
        {   
            result = analyze_msg_received(msg_rec, &key_index, &msg_type, &attack_time);

            if (result == 0)
            {
                manage_msg_received(key_index, msg_type, attack_time);
            
            } // if (result == 0)
        } // if (result == 0)
        
        if (s_initialize_uart == true)
        {
            break;
        }
    } // while(true)
}

/* The Arduino manages 7 keys per satellite board but only 6 piano keys are systematically connected. 
   For 2 boards the 7th key is connected:
   - Board 0:  Arduino key 6 is mapped to piano key 0 which is the leftmost key.
   - Board 6:  Arduino key 48 is mapped to piano key 85 which is the pedal.
   This function does the mapping between Arduino keys and Piano keys.
   Board:         0                     1                       12                    13
   Arduino keys:  0  1  2  3  4  5  6   7  8  9 10 11 12 13 ... 84 85 86 87 88 89 90  91 92 93 94 95 96 97 
   Piano keys:    1  2  3  4  5  6  0   7  8  9 10 11 12 NC ... 73 74 75 76 77 78 NC  79 80 81 82 83 84 NC
   NC stands for Not Connected. 
   */
uint16_t arduino_to_piano_key_index(uint16_t key_index_arduino)
{
    uint16_t key_index_piano; 
    
    if (key_index_arduino == 6)
    {
        key_index_piano = 0;
    } 
    else if (key_index_arduino == 48)
    {
        key_index_piano = PEDAL_KEY_IDX;
    } 
    else 
    {
        key_index_piano = key_index_arduino + 1 - (key_index_arduino / 7);
    }
    
    return(key_index_piano);
}

/* Compute the amplification factor which depends on the attack_time
   We compute a linear function such as: 
   - For time <= Tmin -> amp_factor = 1
   - For time >= Tmax -> amp_factor = 0.1
   Thus, the linear function is: amp_factor = a.time + b
   with: 
   a = -0.9 / (Tmax - Tmin)
   b = 1 - a.Tmin
   e.g For Tmin = 300 and TMax = 10000 the function is:
   a = -9.27e-5 and b = 1.027
*/
float compute_volume(uint32_t attack_time)
{
    float amp_factor;
    float slope;
    float offset;
    
    slope  = -0.9 / (float)(MAX_ATTACK_TIME - MIN_ATTACK_TIME);
    offset = 1.0 - slope * (float)MIN_ATTACK_TIME;

    amp_factor = slope * (float)attack_time + offset;
    
    if (amp_factor > 1.0f)
    {
        amp_factor = 1.0f;
    }
    else if (amp_factor < 0.1f)
    {
        amp_factor = 0.1f;
    }

    return amp_factor; 
}

/* Display data of a note. Useful for debugging.
   Positions are displayed relatively to the first position.*/
void display_sound_data(uint16_t idx) 
{
    size_t first_pos = g_sounds[idx].first_sample_pos;

    g_hw.Print("idx=%d ", idx);
    g_hw.Print("playing=%d ", g_sounds[idx].playing);
    g_hw.Print("key_up=%d ", g_sounds[idx].key_up);
    // g_hw.Print("first_pos=%d ", g_sounds[idx].first_sample_pos);
    g_hw.Print("last_pos=%d ", g_sounds[idx].last_sample_pos - first_pos);
    g_hw.Print("cur_pos=%d ", g_sounds[idx].cur_playing_pos - first_pos);
    g_hw.Print("kup_pos=%d ", g_sounds[idx].key_up_pos - first_pos);
    g_hw.PrintLine("pup_pos=%d", g_sounds[idx].pedal_up_pos - first_pos);
}

/*  Compute sound bank and demo mode
    e.g. For 4 sound banks. 
    Keys 0..3  allow to play 4 sounds without demo. 
    Keys 4..7  allow to play the same 4 sounds with short demo 1.
    Keys 8..11 allow to play the same 4 sounds with long demo 1.
    Keys 12..15  allow to play the same 4 sounds with short demo 2.
    Keys 16..19 allow to play the same 4 sounds with long demo 2.
*/
void compute_bank_idx_and_starting_mode(uint8_t prog_idx, uint8_t *p_sound_bank_idx, 
                                        e_starting_mode* p_starting_mode)
{
    *p_sound_bank_idx = prog_idx % s_number_of_sound_banks;
    if (prog_idx < s_number_of_sound_banks)
    {
        *p_starting_mode = STARTING_MODE_WITHOUT_DEMO;
    }
    else if (prog_idx < 2 * s_number_of_sound_banks)
    {
        *p_starting_mode = STARTING_MODE_WITH_SHORT_DEMO_1;
    }
    else if (prog_idx < 3 * s_number_of_sound_banks)
    {
        *p_starting_mode = STARTING_MODE_WITH_LONG_DEMO_1;
    }
    else if (prog_idx < 4 * s_number_of_sound_banks)
    {
        *p_starting_mode = STARTING_MODE_WITH_SHORT_DEMO_2;
    }
    else if (prog_idx < 5 * s_number_of_sound_banks)
    {
        *p_starting_mode = STARTING_MODE_WITH_LONG_DEMO_2;
    }
}

/* Display data of all sounds. Useful for debugging.
   Positions are displayed relatively to the first position.*/
void display_all_sounds_data(void)
{
    for( uint16_t idx=0; idx<NB_SOUNDS; idx++)
    {
        display_sound_data(idx);
    }
}

/* Main program */
int main(void)
{
    static UartHandler uart;
    uint8_t cur_prog_idx;
    uint8_t sound_bank_idx;
    e_starting_mode starting_mode;

    // Initialise global variables
    initialize_global_variables();

    // Initialise hardware
    g_hw.Init();
    toggle_right_led();

    // Initialise serial log.
    // Set parameter to true to wait for the serial line connection.
    g_hw.StartLog(WAIT_UART_HOST_CONNECTION_TO_START == 1);
    toggle_right_led();

    // Initialise and mount the SD card
    g_hw.PrintLine("Mounting SD card...");
    toggle_right_led();
    mount_sd_card();

    // Read the number of sound banks
    g_hw.PrintLine("Read number of sound banks...");
    s_number_of_sound_banks = read_number_of_sound_banks();
    g_hw.PrintLine("s_number_of_sound_banks=%d", s_number_of_sound_banks);

    // Read current prog
    g_hw.PrintLine("Read current prog...");
    cur_prog_idx = read_current_program();
    g_hw.PrintLine("cur_prog_idx=%d", cur_prog_idx);

    // Compute sound bank and starting mode
    compute_bank_idx_and_starting_mode(cur_prog_idx, &sound_bank_idx, &starting_mode);

    // Read sound bank configuration
    g_hw.PrintLine("Read sound bank configuration...");
    read_sound_bank_config(sound_bank_idx);

    // Read special wav files and load them in RAM.
    g_hw.PrintLine("Loading special wav files in RAM...");
    toggle_right_led();
    load_special_sounds_wav_files_in_ram();

    // Build a sorted list of wav file name (one per note).
    g_hw.PrintLine("Building the list of wav files...");
    toggle_right_led();
    build_notes_wav_notes_file_name_list(sound_bank_idx);

    // Read notes wav files and load them in RAM.
    g_hw.PrintLine("Loading notes wav files in RAM...");
    toggle_right_led();
    load_notes_wav_files_in_ram(sound_bank_idx);

	// Prepare and start the audio call back
    g_hw.PrintLine("Preparing and starting audio call back...");
    toggle_right_led();
    g_hw.SetAudioBlockSize(4); // number of samples handled per callback
	g_hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
	g_hw.StartAudio(AudioCallback);

    // Play different midi files
    if (starting_mode == STARTING_MODE_WITH_SHORT_DEMO_1)
    {
        g_hw.PrintLine("Play some notes from midi file 1...");
        play_one_midi_file(0, 0, 0, 0, 56);
    }
    else if (starting_mode == STARTING_MODE_WITH_LONG_DEMO_1)
    {
        g_hw.PrintLine("Play midi file 1...");
        play_one_midi_file(0, 0, 0, 0, PLAY_ALL_NOTES);
    } 
    else if (starting_mode == STARTING_MODE_WITH_SHORT_DEMO_2)
    {
        g_hw.PrintLine("Play some notes from midi file 2...");
        play_one_midi_file(1, 0, 0, 230, 330);
    }
    else if (starting_mode == STARTING_MODE_WITH_LONG_DEMO_2)
    {
        g_hw.PrintLine("Play midi file 2...");
        play_one_midi_file(1, 0, 0, 1, PLAY_ALL_NOTES);
    }

    // Play the sound "Piano ready".
    g_hw.PrintLine("Play the sound piano ready...");
    toggle_right_led();
    play_special_sound(SOUND_READY_IDX);

    // Play notes received from arduino.
    while(true)
    {
        if (s_initialize_uart == true)
        {
            g_hw.PrintLine("Initializing UART...");
            toggle_right_led();
            initialize_uart(&uart);
            flush_uart(&uart);
            s_initialize_uart = false;
        }   

        g_hw.PrintLine("Waiting for messages from arduino...");
        toggle_right_led();
        play_notes_received_from_arduino(&uart);
    }

} // int main(void)
