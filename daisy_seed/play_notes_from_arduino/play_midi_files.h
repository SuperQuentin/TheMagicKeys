/* 
 *  Header file of play_midi_files.cpp. See this file for more details
 */ 
#ifndef PLAY_MIDI_FILES
#define PLAY_MIDI_FILES

/*************************************************************************************************
* Includes
*************************************************************************************************/
#include <stdlib.h>

/*************************************************************************************************
* Defines
*************************************************************************************************/
#define PLAY_ALL_TRACKS 0xFFFF
#define PLAY_ALL_NOTES  0xFFFFFFFF

/*************************************************************************************************
* Functions
*************************************************************************************************/
extern void play_all_midi_files(void);
extern void play_one_midi_file(uint8_t file_idx, uint16_t first_track_idx, uint16_t last_track_idx, 
                               uint32_t first_note_idx, uint32_t last_note_idx);
#endif //#ifndef PLAY_MIDI_FILES