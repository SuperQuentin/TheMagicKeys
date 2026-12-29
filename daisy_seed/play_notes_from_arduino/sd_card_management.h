/* 
 *  Header file of sd_card_management.cpp. See this file for more details
 */ 
#ifndef SD_CARD_MGMT
#define SD_CARD_MGMT

/*************************************************************************************************
* Includes
*************************************************************************************************/
#include <stdlib.h>

/*************************************************************************************************
* Defines
*************************************************************************************************/

/*************************************************************************************************
* Functions
*************************************************************************************************/
void init_sd_card_mgmt_variables(void);

void mount_sd_card(void);

uint8_t read_current_program(void);
void write_current_program(uint8_t prog_idx);
uint8_t read_number_of_sound_banks(void);
void read_sound_bank_config(uint8_t sound_bank_idx);

void build_sound_bank_path(uint8_t sound_bank_idx, char* path_str);

size_t read_wav_file(char *file_name, uint8_t* ram_address);
void load_special_sounds_wav_files_in_ram(void);
void build_notes_wav_notes_file_name_list(uint8_t sound_bank_idx);
void load_notes_wav_files_in_ram(uint8_t sound_bank_idx);

#endif //#ifndef SD_CARD_MGMT