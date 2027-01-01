  // Constants from Daisy Seed
#define WAV_ENV_START_MS            10      // Wav enveloppe for the attack in milliseconds. 
#define MAX_ATTACK_TIME             100000  // Maximum key velocity (arbitrary unit based on arduino time).
#define MIN_ATTACK_TIME             10000   // Minimum key velocity (arbitrary unit based on arduino time).
#define PEDAL_KEY_INDEX             48

void setup() 
{
    // Configure serial com (USB to serial and serial line)
  Serial.begin(115200);
  Serial1.begin(115200);

}

void loop() 
{
  do
  {
    Serial.println("Choose the test number and type <cr>:");
    String read_str = ReadSerialString();
    int test_nb = read_str.toInt();

    if (test_nb == 1)
    {
      test01();
    }
    else if (test_nb == 2)
    {
      test02();
    }
    else if (test_nb == 3)
    {
      test03();
    }
    else if (test_nb == 4)
    {
      test04();
    }
    else if (test_nb == 5)
    {
      test05();
    }
    else if (test_nb == 6)
    {
      test06();
    }
    else if (test_nb == 7)
    {
      test07();
    }
    else if (test_nb == 8)
    {
      test08();
    }
    else if (test_nb == 9)
    {
      test09();
    }
    else if (test_nb == 10)
    {
      test10();
    }
    else if (test_nb == 20)
    {
      test20();
    }
    else if (test_nb == 21)
    {
      test21();
    }
    else if (test_nb == 30)
    {
      test30();
    }
    else if (test_nb == 31)
    {
      test31();
    }
    else
    {
      Serial.println("Unknown test number");
    }

  } while(true);

}

String ReadSerialString() 
{
  while (Serial.available() == 0) {}      //wait for data available
  String read_str = Serial.readString();  //read until timeout
  read_str.trim();                        // remove any \r \n whitespace at the end of the String
  return read_str;
}

/* Send the KEY_DOWN message on the UART Serial and Serial1 */
void send_key_down_msg(unsigned char key_index, unsigned long time)
{
        Serial.print("SD ");
        Serial.print(key_index);
        Serial.print(" ");
        Serial.print(time);
        Serial.println();

        Serial1.print("SD ");
        Serial1.print(key_index);
        Serial1.print(" ");
        Serial1.print(time);
        Serial1.println();
}

/* Send the KEY_UP message on the UART Serial and Serial1 */
void send_key_up_msg(unsigned char key_index)
{
        Serial.print("SU ");
        Serial.print(key_index);
        Serial.println();

        Serial1.print("SU ");
        Serial1.print(key_index);
        Serial1.println();
}

void test01()
{
    const unsigned long attack_time = MIN_ATTACK_TIME;
    const unsigned char arduino_key_idx = 6;
    
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(WAV_ENV_START_MS/2);
    send_key_up_msg(arduino_key_idx);
}

void test02()
{
    const unsigned char arduino_key_idx = 6;
    
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(500);
    send_key_up_msg(arduino_key_idx);
}

void test03()
{
    const unsigned char arduino_key_idx = 26;
    
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(12 * 1000);
    send_key_up_msg(arduino_key_idx);
}

void test04()
{
    unsigned long attack_time;
    unsigned char arduino_key_idx = 6;
    const unsigned long step_time = (MAX_ATTACK_TIME - MIN_ATTACK_TIME) / 10;
    
    for (attack_time=MIN_ATTACK_TIME-1000; attack_time<=MAX_ATTACK_TIME+10000; attack_time += step_time)
    {
      send_key_down_msg(arduino_key_idx, attack_time);
      delay(500);
      send_key_up_msg(arduino_key_idx);
      delay(500);
    }
}

void test05()
{
    const unsigned char arduino_key_idx = 6;
    
    send_key_down_msg(PEDAL_KEY_INDEX, MIN_ATTACK_TIME);
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(10);
    send_key_up_msg(arduino_key_idx);
    delay(2000);
    send_key_up_msg(PEDAL_KEY_INDEX);
}

void test06()
{
    const unsigned char arduino_key_idx = 6;
    
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(100);
    send_key_down_msg(PEDAL_KEY_INDEX, MIN_ATTACK_TIME);
    send_key_up_msg(arduino_key_idx);
    delay(2000);
    send_key_up_msg(PEDAL_KEY_INDEX);
}

void test07()
{
    const unsigned char arduino_key_idx = 6;
    
    send_key_down_msg(PEDAL_KEY_INDEX, MIN_ATTACK_TIME);
    send_key_up_msg(PEDAL_KEY_INDEX);
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    delay(500);
    send_key_up_msg(arduino_key_idx);
}

void test08()
{
    send_key_down_msg(6, MIN_ATTACK_TIME);
    delay(1000);
    send_key_down_msg(36, MIN_ATTACK_TIME);
    delay(2000);
    send_key_up_msg(6);
    delay(2000);
    send_key_up_msg(36);
}

void test09()
{
    send_key_down_msg(6, MIN_ATTACK_TIME);
    delay(1000);
    send_key_down_msg(36, MIN_ATTACK_TIME);
    delay(2000);
    send_key_up_msg(36);
    delay(2000);
    send_key_up_msg(6);
}

void test10()
{
    for (uint8_t idx=0; idx<10; idx++)
    {
      if (idx >= 0)
      {
        send_key_down_msg(1, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 1)
      {
        send_key_down_msg(6, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 2)
      {
        send_key_down_msg(11, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 3)
      {
        send_key_down_msg(16, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 4)
      {
        send_key_down_msg(21, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 5)
      {
        send_key_down_msg(26, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 6)
      {
        send_key_down_msg(31, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 7)
      {
        send_key_down_msg(36, MIN_ATTACK_TIME);
        delay(500);
      }
      if (idx >= 8)
      {
        send_key_down_msg(41, MIN_ATTACK_TIME);
        delay(500);
      }

      if (idx >= 9)
      {
        send_key_down_msg(46, MIN_ATTACK_TIME);
        delay(500);
      }

      delay(2000);

      send_key_up_msg(1);
      send_key_up_msg(6);
      send_key_up_msg(11);
      send_key_up_msg(16);
      send_key_up_msg(21);
      send_key_up_msg(26);
      send_key_up_msg(31);
      send_key_up_msg(36);
      send_key_up_msg(41);

      delay(1000);
    }
}

void test20()
{
  const unsigned char nb_programs = 50;
  unsigned char daisy_key_idx;
  unsigned char arduino_key_idx;
  
  for (daisy_key_idx = 0; daisy_key_idx < nb_programs; daisy_key_idx++)
  {
    arduino_key_idx = daisy_to_arduino_key_index(daisy_key_idx);
    
    if (   ((daisy_key_idx >= 0) && (daisy_key_idx <= 19))
        || ((daisy_key_idx >= 30) && (daisy_key_idx <= 39)) )
    {
      // Program selection
      send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
      delay(1);
      send_key_up_msg(arduino_key_idx);

      // Wait during program loading
      delay(8000);

      // Wait more time to hear the demo 
      if ( (daisy_key_idx >= 10) && (daisy_key_idx <= 19) )
      {
        delay(5000);
      } 
      else if ( (daisy_key_idx >= 30) && (daisy_key_idx <= 39) ) 
      {
        delay(9000);
      }    
    }
  }
}

void test21()
{
  const unsigned char nb_programs = 50;
  unsigned char daisy_key_idx;
  unsigned char arduino_key_idx;
  
  for (daisy_key_idx=25; daisy_key_idx<nb_programs; daisy_key_idx+=20)
  {
    arduino_key_idx = daisy_to_arduino_key_index(daisy_key_idx);
    
    if ( (daisy_key_idx == 25) || (daisy_key_idx == 45) )
    {
      // Program selection
      send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
      delay(1);
      send_key_up_msg(arduino_key_idx);

      Serial.println("Type any key when the piece of music is terminated:");
      String read_str = ReadSerialString();
    }
  }
}

int daisy_to_arduino_key_index(int daisy_key_idx)
{
    int arduino_key_idx;

    if (daisy_key_idx == 0)
    {
      arduino_key_idx = 6;
    }
    else if (daisy_key_idx == 85)
    {
      arduino_key_idx = 48;
    }
    else
    {
      arduino_key_idx = (daisy_key_idx - 1) * 7/6;
    }
    
    return(arduino_key_idx);
}

void test30()
{
    Serial.println("Choose the piano key index to play and type <cr>:");
    String read_str = ReadSerialString();
    int daisy_key_idx = read_str.toInt();
    int arduino_key_idx = daisy_to_arduino_key_index(daisy_key_idx);    
    send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);
    
    Serial.println("Type any key for KEY_UP:");
    read_str = ReadSerialString();
    send_key_up_msg(arduino_key_idx);
}

void test31()
{
    int arduino_key_idx;
    
    Serial.println("Choose the maximum time in ms to play each note and type <cr>:");
    String read_str = ReadSerialString();
    int delay_ms = read_str.toInt();

    for (int daisy_key_idx=0; daisy_key_idx<85; daisy_key_idx++)
    {
      arduino_key_idx = daisy_to_arduino_key_index(daisy_key_idx);    
      send_key_down_msg(arduino_key_idx, MIN_ATTACK_TIME);

      delay(delay_ms);
      
      send_key_up_msg(arduino_key_idx);

      delay(500);
    }
}
