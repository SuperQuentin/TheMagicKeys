/*
 * This module manages the files on the SD card. 
 */

/*************************************************************************************************
* Includes
*************************************************************************************************/
#include "sd_card_management.h"
#include <stdlib.h>
#include "fatfs.h"
#include "common.h"

/*************************************************************************************************
* Defines
*************************************************************************************************/
// File defining the current program
#define CURRENT_PROG_FILE_PATH "/piano_wav/current_prog"

// File defining the configuration of a sound (e.g. loop_mode)
#define SOUND_CONFIG_FILE_NAME "config"

// Path of special wav files.
#define WAV_SPECIAL_SOUNDS_FILE_PATH "/piano_wav/special"

// Base path for folders containing wav files.
#define WAV_NOTES_BASE_FILE_PATH "/piano_wav"

/*************************************************************************************************
* Variables
*************************************************************************************************/
// Variables containing all the notes wav file names on the SD card.
static char  s_wav_notes_file_name_list[NB_KEYS * MAX_FILE_NAME_LEN];

// Variables containing all the special sounds wav file names on the SD card.
static char  s_wav_special_sounds_file_name_list[NB_SPECIAL_SOUNDS * MAX_FILE_NAME_LEN];

// Variable defining the position of the first note in g_sample_data buffer.
// Notes are after special sounds. This variable does not depend on the 
// program selected because special sounds have always the same size.
static size_t s_first_note_position;

/*************************************************************************************************
* Functions
*************************************************************************************************/
void init_sd_card_mgmt_variables(void)
{
    memset(s_wav_notes_file_name_list, 0, sizeof(s_wav_notes_file_name_list));

    // Special sounds
    memset(s_wav_special_sounds_file_name_list, 0, sizeof(s_wav_special_sounds_file_name_list));
    strcpy(&s_wav_special_sounds_file_name_list[0], "ready.wav");
    strcpy(&s_wav_special_sounds_file_name_list[1 * MAX_FILE_NAME_LEN], "program_charging.wav");
}

/* Mount the SD card */
void mount_sd_card(void)
{
    FRESULT result;
    static SdmmcHandler sd_card;
    static FatFSInterface fsi;

    // Init SD Card
    static SdmmcHandler::Config sd_cfg;
    sd_cfg.Defaults();
    sd_card.Init(sd_cfg);
    
    // Links libdaisy i/o to fatfs driver.
    fsi.Init(FatFSInterface::Config::MEDIA_SD);

    // Mount SD Card
    result = f_mount(&fsi.GetSDFileSystem(), "/", 1);

    if (result != FR_OK)
    {
        g_hw.PrintLine("f_mount result KO");
    }
}
/* Read the file defining the current program index. */
uint8_t read_current_program(void)
{
    static FIL SDFile;
    FRESULT result;
    uint8_t cur_prog_idx = 1;
    static uint8_t byte_read;
    static UINT nb_bytes_read;

    result = f_open(&SDFile, CURRENT_PROG_FILE_PATH, FA_READ);

    if (result == FR_OK)
    {
        result = f_read(&SDFile, &byte_read, 1, &nb_bytes_read);

        if ((result == FR_OK) && (nb_bytes_read == 1))
        {
            cur_prog_idx = byte_read;
        } 
        else
        {
            g_hw.PrintLine("f_read result KO. result=%d nb_bytes_read=%d", result, nb_bytes_read);    
        }

        result = f_close(&SDFile);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_close result KO. result=%d", result);
        }
    }
    else
    {
        g_hw.PrintLine("f_open result KO. result=%d", result);
    }

    return cur_prog_idx;
}

/* Update the file defining the current program index. */
void write_current_program(uint8_t prog_idx)
{   
    static FIL SDFile;
    FRESULT result;
    static UINT nb_bytes_written;
    static uint8_t byte_to_write;

    byte_to_write = prog_idx;
    
    result = f_open(&SDFile, CURRENT_PROG_FILE_PATH, (FA_WRITE) | (FA_CREATE_ALWAYS));

    if (result == FR_OK)
    {
        result = f_write(&SDFile, &byte_to_write, 1, &nb_bytes_written);
        if ((result != FR_OK) || (nb_bytes_written != 1))
        {
            g_hw.PrintLine("f_write result KO. result=%d nb_bytes_written=%d", result, nb_bytes_written);
        } 
        
        result = f_sync(&SDFile);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_sync result KO. result=%d", result);
        }

        result = f_close(&SDFile);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_close result KO. result=%d", result);
        }
    }
    else
    {
        g_hw.PrintLine("f_open result KO. result=%d", result);
    }
}

/* Read the file defining the current bank configuration */
void read_sound_bank_config(uint8_t sound_bank_idx)
{
    char file_path[MAX_FILE_PATH_LEN];
    static FIL SDFile;
    FRESULT result;
    bool loop_mode = false;
    static uint8_t byte_read;
    static UINT nb_bytes_read;

    // Build the file path
    build_sound_bank_path(sound_bank_idx, file_path);
    strcat(file_path, "/");
    strcat(file_path, SOUND_CONFIG_FILE_NAME);

    g_hw.PrintLine("Sound config file_path=%s", file_path);

    // Read the file content
    result = f_open(&SDFile, file_path, FA_READ);

    if (result == FR_OK)
    {
        result = f_read(&SDFile, &byte_read, 1, &nb_bytes_read);

        if ((result == FR_OK) && (nb_bytes_read == 1))
        {
            loop_mode = (byte_read == 1);
        } 
        else
        {
            g_hw.PrintLine("f_read result KO. result=%d nb_bytes_read=%d", result, nb_bytes_read);    
        }

        result = f_close(&SDFile);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_close result KO. result=%d", result);
        }
    }
    else
    {
        g_hw.PrintLine("f_open result KO. result=%d", result);
    }

    g_hw.PrintLine("loop_mode=%d", loop_mode);

    // Set the parameter loop_mode for all the notes of the current sound.
    for (uint8_t sound_idx = 0; sound_idx < NB_KEYS; sound_idx++)
    {
        g_sounds[NB_SPECIAL_SOUNDS + sound_idx].loop_mode = loop_mode;
    }
}

/* Read the wav data of a wav file. Copy the data at RAM address ram_address.
   Return the wav data size (in bytes). */
size_t read_wav_file(char *file_name, uint8_t* ram_address)
{
    static FIL SDFile;
    static WavFileInfo wav_file_info;
    size_t bytesRead;
    FRESULT result;
    size_t wav_data_size = 0;

    // Read wav file info (file size and size to skip to reach sample data)
    result = f_open(&SDFile, file_name, FA_READ);
    if (result == FR_OK)
    {
        result = f_read(&SDFile, (void *)&wav_file_info.raw_data, sizeof(WAV_FormatTypeDef), &bytesRead);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_read result KO. result=%d", result);
        }
        f_close(&SDFile);
    }
    else
    {
        g_hw.PrintLine("f_open result KO. result=%d", result);
    }

    // Read wav file data
    uint32_t file_size = wav_file_info.raw_data.FileSize;
    uint32_t size_to_skip = sizeof(WAV_FormatTypeDef) + wav_file_info.raw_data.SubChunk1Size;

    result = f_open(&SDFile, file_name, FA_READ);

    if (result == FR_OK)
    {
        f_lseek(&SDFile, size_to_skip);

        result = f_read(&SDFile, ram_address, file_size - size_to_skip, &bytesRead);
        if (result != FR_OK)
        {
            g_hw.PrintLine("f_read result KO. result=%d", result);
        }
    
        f_close(&SDFile);

        wav_data_size = bytesRead;
    }
    else
    {
        g_hw.PrintLine("f_open result KO. result=%d", result);
    }

    return(wav_data_size);
}

/* Build the full path where the note wav files are located */
void build_sound_bank_path(uint8_t sound_bank_idx, char* path_str)
{
    char index_str[3];
    
    // Convert program index into a string
    itoa(sound_bank_idx, index_str, 10);

    // Build the full path
    strcpy(path_str, WAV_NOTES_BASE_FILE_PATH);
    strcat(path_str, "/");
    strcat(path_str, "bank_");
    strcat(path_str, index_str);    
}

/* Build a list of all wav files name in the wav directory of the SD card containing notes. */
void build_notes_wav_notes_file_name_list(uint8_t sound_bank_idx)
{
    DIR     dir;
    FRESULT result;
    FILINFO finf;
    size_t file_index;
    char search_path[MAX_FILE_PATH_LEN];
    char index_str[4];
    uint16_t nb_wav_files = 0;

    memset(index_str, 0, sizeof(index_str));

    // Build the search path
    build_sound_bank_path(sound_bank_idx, search_path);
    g_hw.PrintLine("search_path=%s", search_path);

    // Open the directory containing the wav files.
    g_hw.PrintLine("f_opendir");
    result = f_opendir(&dir, search_path);
    if (result != FR_OK)
    {
       g_hw.PrintLine("f_opendir result KO. result=%d", result);
       return;
    }
    
    // Read directory element one by one.
    while (true)
    {
        g_hw.PrintLine("f_readdir");
        result = f_readdir(&dir, &finf);

        if(result != FR_OK || finf.fname[0] == 0)
        {
            g_hw.PrintLine("f_readdir KO. result=%d", result);
            break;
        }

        // Skip element if its a directory or a hidden file.
        if(finf.fattrib & (AM_HID | AM_DIR))
        {
            g_hw.PrintLine("Skip element");
            continue;
        }
        
        // Check if its a wav file. If yes, add it to the list.
        g_hw.PrintLine("finf.fname=%s", finf.fname);

        if(strstr(finf.fname, ".wav") || strstr(finf.fname, ".WAV"))
        {
            g_hw.PrintLine("Wav file found:%s", finf.fname);
            
            // Compute the file index based on the 3 first characters of the file name
            strncpy(&index_str[0], &finf.fname[0], 3);
            file_index = atoi(index_str) - 1;
            
            // Copy the file name at the right file index
            strcpy(&s_wav_notes_file_name_list[file_index * MAX_FILE_NAME_LEN], finf.fname);
            
            nb_wav_files++;
            g_hw.PrintLine("nb_wav_files=%ld", nb_wav_files);
        }
        
        if (nb_wav_files >= NB_KEYS)
        {
            g_hw.PrintLine("Maximum number of files reached");
            break;
        }

    } // End while

    for (size_t idx=0; idx < NB_KEYS; idx++)
    {
        g_hw.PrintLine("file_name=%s", &s_wav_notes_file_name_list[idx * MAX_FILE_NAME_LEN]);
    }
    
    f_closedir(&dir);
}

/* Read and load the special wav file data at the beginning of external RAM.
   Update the position where to load the first note in external RAM.
   Update the g_sounds array fields first_sample_pos, last_sample_pos, nb_samples... */
void load_special_sounds_wav_files_in_ram(void)
{
    size_t cur_sound_pos = 0;
    TSoundData *pCurSound;
    char file_path_and_name[MAX_FILE_PATH_LEN];
    size_t wav_data_size_bytes;
    uint8_t* ram_address;

    for (uint16_t sound_idx = 0; sound_idx < NB_SPECIAL_SOUNDS; sound_idx++)
    {
        // Current sound data
        pCurSound = &g_sounds[sound_idx];
        
        // Build the full file path name
        strcpy(file_path_and_name, WAV_SPECIAL_SOUNDS_FILE_PATH);
        strcat(file_path_and_name, "/");
        strcat(file_path_and_name, &s_wav_special_sounds_file_name_list[sound_idx * MAX_FILE_NAME_LEN]);
        g_hw.PrintLine("file_path_and_name=%s", file_path_and_name);

        // Load the wav data at the current sound position.
        ram_address = (uint8_t*)(&g_sample_data[cur_sound_pos]);
        wav_data_size_bytes = read_wav_file(file_path_and_name, ram_address);

        // For each sound record the position of the first sample, last sample and number of samples.
        pCurSound->first_sample_pos = cur_sound_pos;
        pCurSound->nb_samples = wav_data_size_bytes / 2; // bytes to word size
        pCurSound->last_sample_pos = pCurSound->first_sample_pos + pCurSound->nb_samples - 1;
        
        // Initialise some fields with the first sample position.
        pCurSound->cur_playing_pos = pCurSound->first_sample_pos;
        pCurSound->key_up_pos      = pCurSound->first_sample_pos;
        pCurSound->pedal_up_pos    = pCurSound->first_sample_pos;

        g_hw.PrintLine("Special sound start_position=%d nb_samples=%d", pCurSound->first_sample_pos, pCurSound->nb_samples);

        // Compute the next note position.
        cur_sound_pos += pCurSound->nb_samples;
    }
    
    // Update global variable s_first_note_position
    s_first_note_position = cur_sound_pos;
}

/* Read and load the notes wav file data in external RAM. One file per note.
   After special sounds in external RAM.
   Update the sounds array fields first_sample_pos, last_sample_pos, nb_samples... */
void load_notes_wav_files_in_ram(uint8_t sound_bank_idx)
{
    char file_path_and_name[MAX_FILE_PATH_LEN];
    size_t wav_data_size_bytes = 0;
    size_t cur_note_pos = s_first_note_position;
    uint8_t* ram_address = NULL;
    TSoundData *pCurNote;

    for (uint16_t file_idx = 0; file_idx < NB_KEYS; file_idx++)
    {
        // Current note data
        pCurNote = &g_sounds[NB_SPECIAL_SOUNDS + file_idx];

        // Build the full file path
        build_sound_bank_path(sound_bank_idx, file_path_and_name);
        strcat(file_path_and_name, "/");
        strcat(file_path_and_name, &s_wav_notes_file_name_list[file_idx * MAX_FILE_NAME_LEN]);
        g_hw.PrintLine("file_path_and_name=%s", file_path_and_name);
        
        // Load the wav data at the current note position.
        ram_address = (uint8_t*)(&g_sample_data[cur_note_pos]);
        wav_data_size_bytes = read_wav_file(file_path_and_name, ram_address);

        // For each note record the position of the first sample, last sample and number of samples.
        pCurNote->first_sample_pos = cur_note_pos;
        pCurNote->nb_samples = wav_data_size_bytes / 2; // bytes to word size
        pCurNote->last_sample_pos = pCurNote->first_sample_pos + pCurNote->nb_samples;
        
        // Initialise some fields with the first sample position.
        pCurNote->cur_playing_pos = pCurNote->first_sample_pos;
        pCurNote->key_up_pos      = pCurNote->first_sample_pos;
        pCurNote->pedal_up_pos    = pCurNote->first_sample_pos;

        g_hw.PrintLine("Note start_position=%d nb_samples=%d", pCurNote->first_sample_pos, pCurNote->nb_samples);

        // Compute the next note position.
        cur_note_pos += pCurNote->nb_samples;
    }
}
