/*-------------------------------------------------------------------------------
 * p25p1_pdu_data.c
 * P25p1 PDU Data Decoding
 *
 * LWVMOBILE
 * 2025-03 DSD-FME Florida Man Edition
 *-----------------------------------------------------------------------------*/

#include "dsd.h"

void p25_decode_rsp(uint8_t C, uint8_t T, uint8_t S, char * rsp_string)
{

  if      (C == 0)  sprintf (rsp_string, " ACK (Success);");
  else if (C == 2)  sprintf (rsp_string, " SACK (Retry);");
  else if (C == 1)
  {
    if      (T == 0) sprintf (rsp_string, " NACK (Illegal Format);");
    else if (T == 1) sprintf (rsp_string, " NACK (CRC32 Failure);");
    else if (T == 2) sprintf (rsp_string, " NACK (Memory Full);");
    else if (T == 3) sprintf (rsp_string, " NACK (FSN Sequence Error);");
    else if (T == 4) sprintf (rsp_string, " NACK (Undeliverable);");
    else if (T == 5) sprintf (rsp_string, " NACK (NS/VR Sequence Error);"); //depreciated
    else if (T == 6) sprintf (rsp_string, " NACK (Invalid User on System);");
  }

  //catch all for everything else
  else               sprintf (rsp_string, " Unknown RSP;");

  fprintf (stderr, " Response Packet:%s C: %X; T: %X; S: %X; ", rsp_string, C, T, S);

}

void p25_decode_sap(uint8_t SAP, char * sap_string)
{

  if      (SAP == 0)  sprintf (sap_string, " User Data;");
  else if (SAP == 1)  sprintf (sap_string, " Encrypted User Data;");
  else if (SAP == 2)  sprintf (sap_string, " Circuit Data;");
  else if (SAP == 3)  sprintf (sap_string, " Circuit Data Control;");
  else if (SAP == 4)  sprintf (sap_string, " Packet Data;");
  else if (SAP == 5)  sprintf (sap_string, " Address Resolution Protocol;");
  else if (SAP == 6)  sprintf (sap_string, " SNDCP Packet Data Control;");
  else if (SAP == 15) sprintf (sap_string, " Packet Data Scan Preamble;");
  else if (SAP == 29) sprintf (sap_string, " Packet Data Encryption Support;");
  else if (SAP == 31) sprintf (sap_string, " Extended Address;");
  else if (SAP == 32) sprintf (sap_string, " Registration and Authorization;");
  else if (SAP == 33) sprintf (sap_string, " Channel Reassignment;");
  else if (SAP == 34) sprintf (sap_string, " System Configuration;");
  else if (SAP == 35) sprintf (sap_string, " Mobile Radio Loopback;");
  else if (SAP == 36) sprintf (sap_string, " Mobile Radio Statistics;");
  else if (SAP == 37) sprintf (sap_string, " Mobile Radio Out of Service;");
  else if (SAP == 38) sprintf (sap_string, " Mobile Radio Paging;");
  else if (SAP == 39) sprintf (sap_string, " Mobile Radio Configuration;");
  else if (SAP == 40) sprintf (sap_string, " Unencrypted Key Management;");
  else if (SAP == 41) sprintf (sap_string, " Encrypted Key Management;");
  else if (SAP == 48) sprintf (sap_string, " Location Service;");
  else if (SAP == 61) sprintf (sap_string, " Trunking Control;");
  else if (SAP == 63) sprintf (sap_string, " Encrypted Trunking Control;");

  //catch all for everything else
  else                sprintf (sap_string, " Unknown SAP;");

  fprintf (stderr, "SAP: 0x%02X;%s ", SAP, sap_string);

}

//just decode the type for now, can expand this later on if desired.
void decode_sndcp_pdu (dsd_opts * opts, dsd_state * state, uint16_t len, uint8_t * input)
{

  UNUSED(opts);
  UNUSED(state);
  UNUSED(len);

  uint8_t sn_type = (input[0] >> 4) & 0xF;
  uint8_t sn_ver  = (input[0] >> 0) & 0xF;

  fprintf (stderr, "\n SNDCP ");
  if (sn_type == 0x00)
    fprintf (stderr, "SN-Context Activation Accept; "); //Request if inbound
  else if (sn_type == 0x01)
    fprintf (stderr, "SN-Context Activation Command; ");
  else if (sn_type == 0x02)
    fprintf (stderr, "SN-Context Deactivation Request; ");
  else if (sn_type == 0x03)
    fprintf (stderr, "SN-Context Activation Reject; ");
  else if (sn_type == 0x04)
    fprintf (stderr, "SN-Context UData; ");
  else if (sn_type == 0x05)
    fprintf (stderr, "SN-Context Data; ");
  else
    fprintf (stderr, "SN-Context Reserved Type: %X; ", sn_type);

  if (sn_ver >= 0x01 && sn_ver <= 3)
    fprintf (stderr, "TIA-102 SNDCP Version %d; ", sn_ver);
  else if (sn_ver == 0x08)
    fprintf (stderr, "WAI SNDCP Version 1; ");
  else if (sn_ver > 0x08)
    fprintf (stderr, "WAI Reserved: %X; ", sn_ver);
  else if (sn_ver == 0)
    fprintf (stderr, "Reserved Version: 0; ");
  else fprintf (stderr, "TIA-102 Reserved: %X; ", sn_ver);

  //NOTE: Decoding past this point is very contextual with placement
  //of values in the SNDCP Control PDU, but usually contains values
  //such as NSAPI, NAT, IP Compression Info, IP address, etc depending
  //on type and also on version of that type, so probably not worth it.

  //NOTE: I wrote a skip for NSAPI 0 to get here in the data grant,
  //so we don't have to have a ton of these clog up the event log.

}

void lfsr_64_to_128(uint8_t * iv)
{
  uint64_t lfsr = 0, bit = 0;

  lfsr = ((uint64_t)iv[0] << 56ULL) + ((uint64_t)iv[1] << 48ULL) + ((uint64_t)iv[2] << 40ULL) + ((uint64_t)iv[3] << 32ULL) +
         ((uint64_t)iv[4] << 24ULL) + ((uint64_t)iv[5] << 16ULL) + ((uint64_t)iv[6] << 8ULL)  + ((uint64_t)iv[7] << 0ULL);

  uint8_t cnt = 0, x = 64;

  for(cnt = 0;cnt < 64; cnt++)
  {
    //63,61,45,37,27,14
    // Polynomial is C(x) = x^64 + x^62 + x^46 + x^38 + x^27 + x^15 + 1
    bit = ((lfsr >> 63) ^ (lfsr >> 61) ^ (lfsr >> 45) ^ (lfsr >> 37) ^ (lfsr >> 26) ^ (lfsr >> 14)) & 0x1;
    lfsr = (lfsr << 1) | bit;

    //continue packing iv
    iv[x/8] = (iv[x/8] << 1) + bit;

    x++;
  }

}

void p25_decode_otar(dsd_opts * opts, dsd_state * state, uint8_t * input, int len)
{
  //secondary ES header
  int fake_ptr = 2;
  uint8_t encrypted = 0;
  encrypted = p25_decode_es_header_2(opts, state, input+fake_ptr, &fake_ptr, len);
  uint16_t es_offset = 14; //needed larger variable size
  uint8_t unwrap[48]; memset(unwrap, 0, sizeof(unwrap));
  uint8_t unwrap_success = 0;
  unsigned long long int k1 = 0, k2 = 0, k3 = 0, k4 = 0;

  //debug
  fprintf (stderr, "\n Len of Decryption: %d;", len);

  if (encrypted)
    fprintf (stderr, "\n Encrypted OTAR Message; ");
  else
  {
    uint8_t message_id = input[es_offset+0];
    uint16_t message_len = (input[es_offset+1] << 8) | input[es_offset+2];
    uint8_t message_fmt = input[es_offset+3];
    uint32_t dst_rsi = (input[es_offset+4] << 16) | (input[es_offset+5] << 8) | input[es_offset+6];
    uint32_t src_rsi = (input[es_offset+7] << 16) | (input[es_offset+8] << 8) | input[es_offset+9];
    uint8_t message_num = (input[es_offset+10] << 8) | input[es_offset+11];

    fprintf (stderr, "\n OTAR Message ID: %02X; Len: %d; FMT: %02X; DST: %d; SRC: %d;",
                          message_id, message_len, message_fmt, dst_rsi, src_rsi);

    //optional 2 octet message number, if bits set to 2
    if ( ((message_fmt >> 4) & 3 ) == 2) fprintf (stderr, " #: %d;", message_num);

    fprintf (stderr, "\n"); //line break

    char message_str[36]; memset(message_str, 0, sizeof(message_str));

    if      (message_id == 0x00) sprintf (message_str, " Null;");
    else if (message_id == 0x01) sprintf (message_str, " Capabilities-Command;");
    else if (message_id == 0x02) sprintf (message_str, " Capabilities-Response;");
    else if (message_id == 0x03) sprintf (message_str, " Change-RSI-Command;");
    else if (message_id == 0x04) sprintf (message_str, " Change-RSI-Response;");
    else if (message_id == 0x05) sprintf (message_str, " Changeover-Command;");
    else if (message_id == 0x06) sprintf (message_str, " Changeover-Response;");
    else if (message_id == 0x07) sprintf (message_str, " Delayed-Acknowledgment;");
    else if (message_id == 0x08) sprintf (message_str, " Delete-Key-Command;");
    else if (message_id == 0x09) sprintf (message_str, " Delete-Key-Response;");
    else if (message_id == 0x0A) sprintf (message_str, " Delete-Keyset-Command;");
    else if (message_id == 0x0B) sprintf (message_str, " Delete-Keyset-Response;");
    else if (message_id == 0x0C) sprintf (message_str, " Hello;");
    else if (message_id == 0x0D) sprintf (message_str, " Inventory-Command;");
    else if (message_id == 0x0E) sprintf (message_str, " Inventory-Response;");
    else if (message_id == 0x0F) sprintf (message_str, " Key-Assignment-Command;");
    else if (message_id == 0x10) sprintf (message_str, " Key-Assignment-Response;");
    else if (message_id == 0x13) sprintf (message_str, " Modify-Key-Command;");
    else if (message_id == 0x14) sprintf (message_str, " Modify-Keyset-Attributes-Command;");
    else if (message_id == 0x15) sprintf (message_str, " Modify-Keyset-Attributes-Response;");
    else if (message_id == 0x16) sprintf (message_str, " Negative-Acknowledgment;");
    else if (message_id == 0x17) sprintf (message_str, " No-Service;");
    else if (message_id == 0x1D) sprintf (message_str, " Rekey-Acknowledgment;");
    else if (message_id == 0x1E) sprintf (message_str, " Rekey-Command;");
    else if (message_id == 0x1F) sprintf (message_str, " Set-Date-Time;");
    else if (message_id == 0x20) sprintf (message_str, " Warm Start Command;");
    else if (message_id == 0x21) sprintf (message_str, " Zeroize-Command;");
    else if (message_id == 0x22) sprintf (message_str, " Zeroize-Response;");
    else if (message_id == 0x23) sprintf (message_str, " Deregistration-Command;");
    else if (message_id == 0x24) sprintf (message_str, " Deregistration-Response;");
    else if (message_id == 0x25) sprintf (message_str, " Registration-Command;");
    else if (message_id == 0x26) sprintf (message_str, " Registration-Response;");
    else if (message_id == 0x27) sprintf (message_str, " Unable-to-Decrypt-Response;");
    else                         sprintf (message_str, " Reserved: %02X;", message_id);

    fprintf (stderr, "%s", message_str);
    sprintf (state->event_history_s[0].Event_History_Items[0].text_message, "DST: %d; SRC; %d; %s ", dst_rsi, src_rsi, message_str);

    //Message Format
    uint8_t fmt_rk = (message_fmt >> 6) & 3; //response kind
    uint8_t fmt_mn = (message_fmt >> 4) & 3; //message number presence
    uint8_t fmt_mc = (message_fmt >> 2) & 3; //MAC Code Presence
    uint8_t fmt_sp = (message_fmt >> 7) & 1; //spare bit
    uint8_t fmt_dd = (message_fmt >> 7) & 1; //done bit

    fprintf (stderr, " Response Kind:");
    if (fmt_rk == 0) fprintf (stderr, " None;");
    if (fmt_rk == 1) fprintf (stderr, " Delayed;");
    if (fmt_rk == 2) fprintf (stderr, " Immediate;");
    if (fmt_rk == 3) fprintf (stderr, " Reserved;");

    fprintf (stderr, " Message Numbering:");
    if (fmt_mn == 0) fprintf (stderr, " None;");
    if (fmt_mn == 1) fprintf (stderr, " Reserved;");
    if (fmt_mn == 2) fprintf (stderr, " 2 Octet;");
    if (fmt_mn == 3) fprintf (stderr, " Reserved;");

    fprintf (stderr, " MAC Presence:");
    if (fmt_mc == 0) fprintf (stderr, " None;");
    if (fmt_mc == 1) fprintf (stderr, " Reserved;");
    if (fmt_mc == 2) fprintf (stderr, " Enhanced (AES);");
    if (fmt_mc == 3) fprintf (stderr, " DES;");

    if (fmt_sp == 1) fprintf (stderr, " SP: %d;", fmt_sp);
    if (fmt_dd == 1) fprintf (stderr, " Done;");

    //continue to message body
    if (fmt_mn == 2) es_offset += 12;
    else es_offset += 10; //should only be 10 if message number octets are not present
    if (message_id == 0x20) //Warm Start Command
    {
      //Decryption Instruction Block
      uint8_t ws_di_fmt  = input[es_offset+0]; //decryption instruction format
      uint8_t ws_alg_id  = input[es_offset+1];
      uint16_t ws_key_id = (input[es_offset+2] << 8) | input[es_offset+3];

      //if MI is present, then advance the offset by 9
      if (ws_di_fmt) es_offset += 9; //just guessing here

      //Unique Key Item Block
      uint8_t ws_key_len  = input[es_offset+4];
      uint8_t ws_alg_id2  = input[es_offset+5];
      uint8_t ws_key_fmt  = input[es_offset+6];
      uint16_t ws_st_loc  = (input[es_offset+7] << 8) | input[es_offset+8];
      uint16_t ws_key_id2 = (input[es_offset+9] << 8) | input[es_offset+10];

      fprintf (stderr, "\n Warm Start ENC Block - DIF: %02X; ALG: %02X; KID: %04X; ", ws_di_fmt, ws_alg_id, ws_key_id);
      fprintf (stderr, "\n Warm Start KEY Block - Len: %d; ALG: %02X; Key FMT: %02X; LOC: %04X (%d); KID: %04X; ",
                            ws_key_len, ws_alg_id2, ws_key_fmt, ws_st_loc, ws_st_loc, ws_key_id2);

      es_offset += 11;

      if (ws_key_fmt & 0x80)
        fprintf (stderr, "is KEK;");
      else fprintf (stderr, "is TEK;");

      if (ws_key_fmt & 0x20)
        fprintf (stderr, " Delete;");
      else fprintf (stderr, " Add;");

      if (ws_key_fmt & 0x1F)
      {
        uint8_t key_name_len = ws_key_fmt & 0x1F;
        fprintf (stderr, " Key Name Len: %d; Name: ", ws_key_fmt);
        //decode name with ascii chars //TODO: Sanity Check on len and ascii chars
        // for (uint8_t x = 0; x < key_name_len; x++)
        //   fprintf (stderr, "%c", input[es_offset+x]);
        es_offset += key_name_len;
      }

      //Unwrap Key
      unwrap_success = aes_key_unwrap_setup(state, ws_key_id, input+es_offset, unwrap);

      if (unwrap_success)
      {
        for (unsigned long long int i = 0; i < 8; i++)
        {
          k1 <<= 8;
          k1 |= unwrap[i+8];

          k2 <<= 8;
          k2 |= unwrap[i+16];

          k3 <<= 8;
          k3 |= unwrap[i+24];

          k4 <<= 8;
          k4 |= unwrap[i+32];

        }

        state->rkey_array[ws_key_id2+0x0000] = k1;
        state->rkey_array[ws_key_id2+0x0101] = k2;
        state->rkey_array[ws_key_id2+0x0201] = k3;
        state->rkey_array[ws_key_id2+0x0301] = k4;

        //debug
        fprintf (stderr, "\n    KEY: %016llX", k1);
        fprintf (stderr, "%016llX", k2);
        fprintf (stderr, "%016llX", k3);
        fprintf (stderr, "%016llX", k4);

        sprintf (state->event_history_s[0].Event_History_Items[0].text_message, "Warm Start; KEK: %04X; KID: %04X; KEY: Unwrap Success! Temp TEK Aquired;", ws_key_id, ws_key_id2);

      }
      //unwrap failure
      else sprintf (state->event_history_s[0].Event_History_Items[0].text_message, "Warm Start; KEK: %04X; KID: %04X; KEY: Unwrap Failure! Incorrect KEK?", ws_key_id, ws_key_id2);
      //next optional values will be the key name (0 to 31 octets)
    }

    else if (message_id == 0x1E) //Re-Key Command
    {
      //Decryption Instruction Block
      uint8_t rk_di_fmt  = input[es_offset+0]; //decryption instruction format
      uint8_t rk_alg_id  = input[es_offset+1];
      uint16_t rk_key_id = (input[es_offset+2] << 8) | input[es_offset+3];

      //if MI is present, then advance the offset by 9
      if (rk_di_fmt) es_offset += 9; //just guessing here

      int end = 5; //arbitrary value

      //Keysets Block
      uint8_t rk_keyset_num = input[es_offset+4];
      es_offset += 5;

      //keyset loop
      for (int n = 0; n < end; n++)
      {

        uint8_t rk_keyset_fmt = input[es_offset+0];
        uint8_t rk_keyset_id  = input[es_offset+1];
        uint16_t rk_alg_id2   = input[es_offset+2];
        es_offset += 3;

        end = (int)rk_keyset_num;

        //sanity (best value?)
        if (end > 5) end = 5;

        fprintf (stderr, "\n Re-Key ENC Block - DIF: %02X; ALG: %02X; KID: %04X;", rk_di_fmt, rk_alg_id, rk_key_id);
        fprintf (stderr, "\n Re-Key Keyset Block - Number of Keysets: %d; Keyset Format: %02X; Keyset ID: %02X; ALG: %02X;",
                              rk_keyset_num, rk_keyset_fmt, rk_keyset_id, rk_alg_id2);

        if (rk_keyset_fmt & 0x80)
          fprintf (stderr, " Contains KEK(s);");
        else fprintf (stderr, " Contains TEK(s);");

        if (rk_keyset_fmt & 0x40) ////present if bit 6 of the keyset format is set to 1
        {
          uint32_t rk_res = (input[es_offset+0] << 16) | (input[es_offset+1] << 8) | input[es_offset+2];
          fprintf (stderr, " RES: %06X;", rk_res);
          es_offset += 3;
        }

        if (rk_keyset_fmt & 0x20) //present if bit 5 of the keyset format is set to 1
        {
          uint16_t rk_date = (input[es_offset+0] << 8) | input[es_offset+1];
          fprintf (stderr, " Date: %02d.%02d.%04d; (%04X);", ((rk_date >> 12) & 0xF), ((rk_date >> 8) & 0x1F), ((rk_date >> 0) & 0x7F)+2000, rk_date);
          es_offset += 2;
        }

        if (rk_keyset_fmt & 0x1F)
        {
          uint8_t keyset_name_len = rk_keyset_fmt & 0x1F;
          fprintf (stderr, " Keyset Name Len: %d; Name: ", keyset_name_len);
          //decode name with ascii chars //TODO: Sanity Check on len and ascii chars
          // for (uint8_t x = 0; x < keyset_name_len; x++)
          //   fprintf (stderr, "%c", input[es_offset+x]);
          es_offset += keyset_name_len;
        }

        //Decode len and number of keys
        uint8_t rs_key_len = input[es_offset+0];
        uint8_t rs_num_keys = input[es_offset+1];

        es_offset += 2; //1, or 2?

        fprintf (stderr, "\n Re-Key Key Block - Len: %d; #Keys: %d;",
                                rs_key_len, rs_num_keys);
        

        //run loop for each key in this keyset
        for (uint8_t k = 0; k < rs_num_keys; k++)
        {
          //this information is the start of the key loop
          uint8_t rs_key_form = input[es_offset+0];
          uint16_t rs_sto_locn = (input[es_offset+1] << 8) | input[es_offset+2];
          uint16_t rs_this_kid = (input[es_offset+3] << 8) | input[es_offset+4];

          //may want to break this into two sections, one for len and #keys, and then one for each subsequent key value stored
          fprintf (stderr, "\n Re-Key Key Block - Key FMT: %02X; LOC: %04X (%d); KID: %04X; ",
                                  rs_key_form, rs_sto_locn, rs_sto_locn, rs_this_kid);

          es_offset += 5;

          if (rs_key_form & 0x80)
            fprintf (stderr, "is KEK;");
          else fprintf (stderr, "is TEK;");

          if (rs_key_form & 0x20)
            fprintf (stderr, " Delete;");
          else fprintf (stderr, " Add;");

          if (rs_key_form & 0x1F)
          {
            uint8_t key_name_len = rs_key_form & 0x1F;
            fprintf (stderr, " Key Name Len: %d; Name: ", key_name_len);
            //decode name with ascii chars //TODO: Sanity Check on len and ascii chars
            // for (uint8_t x = 0; x < key_name_len; x++)
            //   fprintf (stderr, "%c", input[es_offset+x]);
            es_offset += key_name_len;
          }

          //unwrap key starting at this offset value
          unwrap_success = aes_key_unwrap_setup(state, rk_key_id, input+es_offset, unwrap);

          char rekey_str[25]; memset(rekey_str, 0, sizeof(rekey_str));
          if (unwrap_success)
            sprintf (rekey_str, "KID: %04X; Success! ", rs_this_kid);
          else sprintf (rekey_str, "KID: %04X; Fail! ", rs_this_kid);
          strcat (state->event_history_s[0].Event_History_Items[0].text_message, rekey_str);

          //TODO: extract unwrapped key if successful, and append to rkey_array and also possibly to key.csv file
          k1 = 0; k2 = 0; k3 = 0; k4 = 0;
          if (unwrap_success)
          {
            for (unsigned long long int i = 0; i < 8; i++)
            {
              k1 <<= 8;
              k1 |= unwrap[i+8];

              k2 <<= 8;
              k2 |= unwrap[i+16];

              k3 <<= 8;
              k3 |= unwrap[i+24];

              k4 <<= 8;
              k4 |= unwrap[i+32];

            }

            state->rkey_array[rs_this_kid+0x0000] = k1;
            state->rkey_array[rs_this_kid+0x0101] = k2;
            state->rkey_array[rs_this_kid+0x0201] = k3;
            state->rkey_array[rs_this_kid+0x0301] = k4;

            //debug
            fprintf (stderr, "\n    KEY: %016llX", k1);
            fprintf (stderr, "%016llX", k2);
            fprintf (stderr, "%016llX", k3);
            fprintf (stderr, "%016llX", k4);

            //write newly unwrapped key to key file, if not FFFF temp tek
            if (opts->key_in_file[0] != 0)
            {
              char * timestr = NULL;
              char * datestr = NULL;
              timestr = getTime(); //disable if memory leak arises
              datestr = getDate(); //disable if memory leak arises

              FILE * fp;
              fp = fopen(opts->key_in_file, "a");
              if (fp == NULL)
                printf("Unable to open file '%s'\n", opts->key_in_file);
              else
              {
                fprintf (fp, "\n");
                fprintf (fp, "%04X,", rs_this_kid);
                fprintf (fp, "%016llX,", k1);
                fprintf (fp, "%016llX,", k2);
                fprintf (fp, "%016llX,", k3);
                fprintf (fp, "%016llX,", k4);
                fprintf (fp, "OTAR REKEY,");
                fprintf (fp, "RSI: %d,", dst_rsi);
                fprintf (fp, "%s_%s", datestr, timestr);
                fclose (fp);
                fp = NULL;
              }

              if (timestr != NULL)
                free (timestr);
              timestr = NULL;

              if (datestr != NULL)
                free (datestr);
              datestr = NULL;

            }

          }
          
          es_offset += rs_key_len;

        } //end key k loop

      } //end keyset n loop

      //TODO: Extract and Calculate MAC
      // es_offset += 6; //seems to vary
      // uint8_t  mac_alg = input[es_offset+0];
      // uint16_t mac_kid = (input[es_offset+1] << 8) | input[es_offset+2];
      // uint32_t mac_bytes = (input[es_offset+3] << 24) | (input[es_offset+4] << 16) | (input[es_offset+5] << 8) | input[es_offset+6];
      // fprintf (stderr, "\n MAC ALG: %02X; MAC KID: %04X; MAC Bytes: %08X", mac_alg, mac_kid, mac_bytes);

    } //End Re-Key Command

    else if (message_id == 0x13) //Modify-Key Command (just copy and paste of RE-KEY minus keyset loop)
    {
      //Decryption Instruction Block
      uint8_t rk_di_fmt  = input[es_offset+0]; //decryption instruction format
      uint8_t rk_alg_id  = input[es_offset+1];
      uint16_t rk_key_id = (input[es_offset+2] << 8) | input[es_offset+3];
      es_offset += 4;

      //if MI is present, then advance the offset by 9
      if (rk_di_fmt) es_offset += 9; //just guessing here

      //redo offset values with removed values from rekey
      uint8_t rk_keyset_id  = input[es_offset+0];
      uint16_t rk_alg_id2   = input[es_offset+1];
      es_offset += 2;

      fprintf (stderr, "\n Mod-Key ENC Block - DIF: %02X; ALG: %02X; KID: %04X;", rk_di_fmt, rk_alg_id, rk_key_id);
      fprintf (stderr, "\n Mod-Key Keyset Block - Keyset ID: %02X; ALG: %02X;", rk_keyset_id, rk_alg_id2);

      //Decode len and number of keys
      uint8_t rs_key_len = input[es_offset+0];
      uint8_t rs_num_keys = input[es_offset+1];

      es_offset += 2;

      fprintf (stderr, "\n Mod-Key Key Block - Len: %d; #Keys: %d;", rs_key_len, rs_num_keys);      

      //run loop for each key in this keyset
      for (uint8_t k = 0; k < rs_num_keys; k++)
      {
        //this information is the start of the key loop
        uint8_t rs_key_form = input[es_offset+0];
        uint16_t rs_sto_locn = (input[es_offset+1] << 8) | input[es_offset+2];
        uint16_t rs_this_kid = (input[es_offset+3] << 8) | input[es_offset+4];

        fprintf (stderr, "\n Re-Key Key Block - Key FMT: %02X; LOC: %04X (%d); KID: %04X; ",
                                rs_key_form, rs_sto_locn, rs_sto_locn, rs_this_kid);

        es_offset += 5;

        if (rs_key_form & 0x80)
          fprintf (stderr, "is KEK;");
        else fprintf (stderr, "is TEK;");

        if (rs_key_form & 0x20)
          fprintf (stderr, " Delete;");
        else fprintf (stderr, " Add;");

        if (rs_key_form & 0x1F)
        {
          uint8_t key_name_len = rs_key_form & 0x1F;
          fprintf (stderr, " Key Name Len: %d; Name: ", key_name_len);
          //decode name with ascii chars //TODO: Sanity Check on len and ascii chars
          // for (uint8_t x = 0; x < key_name_len; x++)
          //   fprintf (stderr, "%c", input[es_offset+x]);
          es_offset += key_name_len;
        }

        //unwrap key starting at this offset value
        unwrap_success = aes_key_unwrap_setup(state, rk_key_id, input+es_offset, unwrap);

        //TODO: extract unwrapped key if successful, and append to rkey_array and also possibly to key.csv file
        k1 = 0; k2 = 0; k3 = 0; k4 = 0;
        if (unwrap_success)
        {
          for (unsigned long long int i = 0; i < 8; i++)
          {
            k1 <<= 8;
            k1 |= unwrap[i+8];

            k2 <<= 8;
            k2 |= unwrap[i+16];

            k3 <<= 8;
            k3 |= unwrap[i+24];

            k4 <<= 8;
            k4 |= unwrap[i+32];

          }

          state->rkey_array[rs_this_kid+0x0000] = k1;
          state->rkey_array[rs_this_kid+0x0101] = k2;
          state->rkey_array[rs_this_kid+0x0201] = k3;
          state->rkey_array[rs_this_kid+0x0301] = k4;

          //debug
          fprintf (stderr, "\n    KEY: %016llX", k1);
          fprintf (stderr, "%016llX", k2);
          fprintf (stderr, "%016llX", k3);
          fprintf (stderr, "%016llX", k4);

          //write newly unwrapped key to key file, if not FFFF temp tek
          if (opts->key_in_file[0] != 0)
          {
            char * timestr = NULL;
            char * datestr = NULL;
            timestr = getTime(); //disable if memory leak arises
            datestr = getDate(); //disable if memory leak arises

            FILE * fp;
            fp = fopen(opts->key_in_file, "a");
            if (fp == NULL)
              printf("Unable to open file '%s'\n", opts->key_in_file);
            else
            {
              fprintf (fp, "\n");
              fprintf (fp, "%04X,", rs_this_kid);
              fprintf (fp, "%016llX,", k1);
              fprintf (fp, "%016llX,", k2);
              fprintf (fp, "%016llX,", k3);
              fprintf (fp, "%016llX,", k4);
              fprintf (fp, "OTAR MODKEY,");
              fprintf (fp, "RSI: %d,", dst_rsi);
              fprintf (fp, "%s_%s", datestr, timestr);
              fclose (fp);
              fp = NULL;
            }

            if (timestr != NULL)
              free (timestr);
            timestr = NULL;

            if (datestr != NULL)
              free (datestr);
            datestr = NULL;

          }

        }
        
        es_offset += rs_key_len;

      } //end key k loop

      //TODO: Extract and Calculate MAC
      // es_offset += 6; //seems to vary
      // uint8_t  mac_alg = input[es_offset+0];
      // uint16_t mac_kid = (input[es_offset+1] << 8) | input[es_offset+2];
      // uint32_t mac_bytes = (input[es_offset+3] << 24) | (input[es_offset+4] << 16) | (input[es_offset+5] << 8) | input[es_offset+6];
      // fprintf (stderr, "\n MAC ALG: %02X; MAC KID: %04X; MAC Bytes: %08X", mac_alg, mac_kid, mac_bytes);

    } //End Modify-Key Command

  }
}

uint8_t p25_decrypt_pdu(dsd_opts * opts, dsd_state * state, uint8_t * input, uint8_t alg_id, uint16_t key_id, unsigned long long int mi, int len)
{

  UNUSED(opts);
  uint8_t encrypted = 1;

  int i = 0;
  int ks_idx = 0;
  uint8_t ks_bytes[3096]; memset (ks_bytes, 0, sizeof(ks_bytes));

  //create keystream
  if (alg_id == 0x84 || alg_id == 0x89)
  {
    //aes specific arrays and things
    uint8_t aes_iv[16];  memset (aes_iv, 0, sizeof(aes_iv));
    uint8_t aes_key[32]; memset (aes_key, 0, sizeof(aes_key));
    uint8_t empt[64];    memset (empt, 0, sizeof(empt));

    uint8_t akl = 0; //aes key loaded into array flag
    unsigned long long int a1 = state->rkey_array[key_id+0x000];
    unsigned long long int a2 = state->rkey_array[key_id+0x101];
    unsigned long long int a3 = state->rkey_array[key_id+0x201];
    unsigned long long int a4 = state->rkey_array[key_id+0x301];

    //checkdown to see if anything in a1-a4
    if ( (a1 == 0) && (a2 == 0) && (a3 == 0) && (a4 == 0) )
    {
      //try loading from state->H instead (could clash if keys loaded that trigger any a1-a4 above)
      a1 = state->K1;
      a2 = state->K2;
      a3 = state->K3;
      a4 = state->K4;
    }

    //loader for aes keys
    for (uint64_t i = 0; i < 8; i++)
    {
      aes_key[i+0]   = (a1 >> (56ULL-(i*8))) & 0xFF;
      aes_key[i+8]   = (a2 >> (56ULL-(i*8))) & 0xFF;
      aes_key[i+16]  = (a3 >> (56ULL-(i*8))) & 0xFF;
      aes_key[i+24]  = (a4 >> (56ULL-(i*8))) & 0xFF;
    }

    //check to see if a key is loaded into any part of the array
    if (memcmp(aes_key, empt, sizeof(aes_key)) != 0) akl = 1;
    else akl = 0;

    //convert mi to aes_iv and expand it
    aes_iv[0] = ((mi & 0xFF00000000000000) >> 56);
    aes_iv[1] = ((mi & 0xFF000000000000) >> 48);
    aes_iv[2] = ((mi & 0xFF0000000000) >> 40);
    aes_iv[3] = ((mi & 0xFF00000000) >> 32);
    aes_iv[4] = ((mi & 0xFF000000) >> 24);
    aes_iv[5] = ((mi & 0xFF0000) >> 16);
    aes_iv[6] = ((mi & 0xFF00) >> 8);
    aes_iv[7] = ((mi & 0xFF) >> 0);

    lfsr_64_to_128(aes_iv);

    ks_idx = 16; //offset for OFB discard round

    if (akl == 1)
    {
      int nblocks = (len / 16) + 1;
      if (alg_id == 0x84) //AES256
        aes_ofb_keystream_output (aes_iv, aes_key, ks_bytes, 2, nblocks);
      else aes_ofb_keystream_output (aes_iv, aes_key, ks_bytes, 0, nblocks);

      fprintf (stderr, "\n Key: ");
      for (i = 0; i < 32; i++)
      {
        if ( (i != 0) && ((i%8) == 0) )
          fprintf (stderr, " ");
        fprintf (stderr, "%02X", aes_key[i]);
      }

      encrypted = 0;
    }

    fprintf (stderr, "\n IV(128): ");
    for (i = 0; i < 16; i++)
      fprintf (stderr, "%02X", aes_iv[i]);

  }

  if (alg_id == 0x81) //DES56
  {

    int nblocks = (len / 8) + 1;
    unsigned long long int des_key = 0;

    des_key = state->rkey_array[key_id];

    //if no key loaded from loader, check state->R for key
    if (des_key == 0) des_key = state->R;

    ks_idx = 8;   //offset for OFB discard round

    if (des_key)
      des_multi_keystream_output (mi, des_key, ks_bytes, 1, nblocks);

    encrypted = 0;

    //debug, print key, iv, and keystream stuff
    fprintf (stderr, "\n Key: %16llX", des_key);

  }

  if (alg_id == 0xAA) //RC4, or 'ADP'
  {

    unsigned long long int rc4_key = 0;

    rc4_key = state->rkey_array[key_id];

    //if no key loaded from loader, check state->R for key
    if (rc4_key == 0) rc4_key = state->R;

    ks_idx = 0;   //offset

    uint8_t rc4_kiv[13]; memset (rc4_kiv, 0, sizeof(rc4_key));

    rc4_kiv[0] = ((rc4_key & 0xFF00000000) >> 32);
    rc4_kiv[1] = ((rc4_key & 0xFF000000) >> 24);
    rc4_kiv[2] = ((rc4_key & 0xFF0000) >> 16);
    rc4_kiv[3] = ((rc4_key & 0xFF00) >> 8);
    rc4_kiv[4] = ((rc4_key & 0xFF) >> 0);

    rc4_kiv[5]  = ((mi & 0xFF00000000000000) >> 56);
    rc4_kiv[6]  = ((mi & 0xFF000000000000) >> 48);
    rc4_kiv[7]  = ((mi & 0xFF0000000000) >> 40);
    rc4_kiv[8]  = ((mi & 0xFF00000000) >> 32);
    rc4_kiv[9]  = ((mi & 0xFF000000) >> 24);
    rc4_kiv[10] = ((mi & 0xFF0000) >> 16);
    rc4_kiv[11] = ((mi & 0xFF00) >> 8);
    rc4_kiv[12] = ((mi & 0xFF) >> 0);

    if (rc4_key)
      rc4_block_output (256, 13, len, rc4_kiv, ks_bytes);

    encrypted = 0;

    //debug, print key, iv, and keystream stuff
    fprintf (stderr, "\n Key: %16llX", rc4_key);

  }

  //debug input offset
  // fprintf (stderr, "\n INPUT: ");
  // for (i = 0; i < 16; i++)
  //   fprintf (stderr, "%02X", input[i]);

  // fprintf (stderr, "\n    KS: ");
  // for (i = 0; i < 16; i++)
  //   fprintf (stderr, "%02X", ks_bytes[i]);

  //apply keystream
  for (i = 0; i < len; i++) //need to subtract pad bytes and crc bytes from keystream application
    input[i] ^= ks_bytes[i+ks_idx];

  if (alg_id == 0x80) encrypted = 0;

  return encrypted;
}

//SAP 1
uint8_t p25_decode_es_header(dsd_opts * opts, dsd_state * state, uint8_t * input, uint8_t * sap, int * ptr, int len)
{

  uint8_t encrypted = 0;

  uint8_t bits[13*8]; memset (bits, 0, sizeof(bits));
  unpack_byte_array_into_bit_array(input, bits, 13);

  fprintf (stderr, "%s",KYEL);
  unsigned long long int mi = (unsigned long long int)ConvertBitIntoBytes(bits, 64);
  uint8_t  mi_res = (uint8_t)ConvertBitIntoBytes(bits+64, 8);
  uint8_t  alg_id = (uint8_t)ConvertBitIntoBytes(bits+72, 8);
  uint16_t key_id = (uint16_t)ConvertBitIntoBytes(bits+80, 16);
  fprintf (stderr, "\n ES Aux Encryption Header; ALG: %02X; KEY ID: %04X; MI: %016llX; ", alg_id, key_id, mi);
  if (mi_res != 0)
    fprintf (stderr, " RES: %02X;", mi_res);

  //The Auxiliary Header signals the actual SAP value of the encrypted message (this byte is not encrypted)
  uint8_t aux_res = (uint8_t)ConvertBitIntoBytes(&bits[96], 2); //these two bits should always be signalled as 1's, so 0b11, and if combined with the 2ndary SAP, 0xC0 if SAP == 0x00
  uint8_t aux_sap = (uint8_t)ConvertBitIntoBytes(&bits[98], 6); //the SAP of the message that is encrypted immediately after
  char aux_sap_string[99];
  p25_decode_sap (aux_sap, aux_sap_string);
  fprintf (stderr, "%s",KNRM);
  UNUSED(aux_res);

  //Decrypt PDU
  if (alg_id != 0x80)
    encrypted = p25_decrypt_pdu(opts, state, input+13, alg_id, key_id, mi, len-13);

  *sap = aux_sap;
  *ptr += 13;

  //append enc at this point
  if (encrypted)
  {
    char ess_str[200]; memset(ess_str, 0, sizeof(ess_str));
    sprintf (ess_str, "ALG: %02X; KID: %04X; SAP:%02X;%s", alg_id, key_id, aux_sap, aux_sap_string);
    strcat (state->dmr_lrrp_gps[0], ess_str);
  }

  return encrypted;

}

//alternate configuration for this (no Aux SAP)
uint8_t p25_decode_es_header_2(dsd_opts * opts, dsd_state * state, uint8_t * input, int * ptr, int len)
{

  uint8_t encrypted = 0;

  uint8_t bits[12*8]; memset (bits, 0, sizeof(bits));
  unpack_byte_array_into_bit_array(input, bits, 12);

  fprintf (stderr, "%s",KYEL);
  uint8_t  alg_id = (uint8_t)ConvertBitIntoBytes(bits+0, 8);
  uint16_t key_id = (uint16_t)ConvertBitIntoBytes(bits+8, 16);
  unsigned long long int mi = (unsigned long long int)ConvertBitIntoBytes(bits+24, 64);
  uint8_t  mi_res = (uint8_t)ConvertBitIntoBytes(bits+88, 8);
  fprintf (stderr, "\n ES Aux Encryption Header 2; ALG: %02X; KEY ID: %04X; MI: %016llX;", alg_id, key_id, mi);
  if (mi_res != 0)
    fprintf (stderr, " RES: %02X;", mi_res);
  fprintf (stderr, "%s",KNRM);

  //Decrypt PDU
  if (alg_id != 0x80)
    encrypted = p25_decrypt_pdu(opts, state, input+12, alg_id, key_id, mi, len-12);

  *ptr += 12;

  return encrypted;

}

//SAP 31 //Extended Addressing
void p25_decode_extended_address(dsd_opts * opts, dsd_state * state, uint8_t * input, uint8_t * sap, int * ptr)
{

  UNUSED(opts);

  uint8_t bits[12*8]; memset (bits, 0, sizeof(bits));
  unpack_byte_array_into_bit_array(input, bits, 12);

  uint8_t  ea_sap  = (uint8_t)ConvertBitIntoBytes(bits+10, 6);
  uint8_t  ea_mfid = (uint8_t)ConvertBitIntoBytes(bits+16, 6);
  uint32_t ea_llid = (uint32_t)ConvertBitIntoBytes(bits+24, 24);
  uint32_t ea_res  = (uint32_t)ConvertBitIntoBytes(bits+48, 32);
  uint16_t ea_crc  = (uint16_t)ConvertBitIntoBytes(bits+80, 16);

  fprintf (stderr, "\n Extended Addressing Header; MFID: %02X; SRC LLID: %d; RES: %08X; CRC: %04X; ", ea_mfid, ea_llid, ea_res, ea_crc);
  char ea_sap_string[99];
  p25_decode_sap (ea_sap, ea_sap_string);
  UNUSED(ea_sap_string);

  //Print to Data Call String for Ncurses Terminal
  state->lastsrc = ea_llid;
  char ea_str[200]; memset(ea_str, 0, sizeof(ea_str));
  sprintf (ea_str, "EXT ADD SRC: %d; SAP:%02X;%s", ea_llid, ea_sap, ea_sap_string);
  strcat (state->dmr_lrrp_gps[0], ea_str);

  *sap = ea_sap;
  *ptr += 12;

}

//PDU Format Header Decode
void p25_decode_pdu_header(dsd_opts * opts, dsd_state * state, uint8_t * input)
{

  UNUSED(opts);

  uint8_t an   = (input[0] >> 6) & 0x1;
  uint8_t io   = (input[0] >> 5) & 0x1;
  uint8_t fmt  = input[0] & 0x1F;
  uint8_t sap  = input[1] & 0x3F;
  uint8_t MFID = input[2];
  uint32_t address = (input[3] << 16) | (input[4] << 8) | input[5];
  uint8_t blks = input[6] & 0x7F;

  uint8_t fmf = (input[6] >> 7) & 0x1;
  uint8_t pad = input[7] & 0x1F;
  uint8_t ns = (input[8] >> 4) & 0x7;
  uint8_t fsnf = input[8] & 0xF;
  uint8_t offset = input[9] & 0x3F;

  //response packet
  uint8_t class  = (input[1] >> 6) & 0x3;
  uint8_t type   = (input[1] >> 3) & 0x7;
  uint8_t status = (input[1] >> 0) & 0x7;

  fprintf (stderr, "%s",KGRN);
  fprintf (stderr, " P25 Data - AN: %d; IO: %d; FMT: %02X; ", an, io, fmt);
  char sap_string[40]; sprintf (sap_string, "%s", " ");
  char rsp_string[40]; sprintf (rsp_string, "%s", " ");
  if (fmt != 3) p25_decode_sap (sap, sap_string); //decode SAP to see what kind of data we are dealing with
  else          p25_decode_rsp (class, type, status, rsp_string); //decode the response type (ack, nack, sack)
  if (sap != 61 && sap != 63) //Not too interested in viewing these on trunking control, just data packets mostly
    fprintf (stderr, "\n F: %d; Blocks: %02X; Pad: %d; NS: %d; FSNF: %d; Offset: %d; MFID: %02X;", fmf, blks, pad, ns, fsnf, offset, MFID);
  if (io == 1 && sap != 61 && sap != 63) //destination address if IO bit set
    fprintf (stderr, " DST LLID: %d;", address);
  else if (io == 0 && sap != 61 && sap != 63) //Source address if IO bit not set
    fprintf (stderr, " SRC LLID: %d;", address);
  //Print to Data Call String for Ncurses Terminal
  if (sap != 61 && sap != 63 && fmt != 3)
    sprintf (state->dmr_lrrp_gps[0], "Data Call:%s SAP:%02X; LLID: %d; ", sap_string, sap, address);
  else if (sap != 61 && sap != 63 && fmt == 3)
  {
      //watchdog the data call and make it push to event history
      sprintf (state->dmr_lrrp_gps[0], "Data Call Response:%s LLID: %d; ", rsp_string, address);
      state->lastsrc = 0xFFFFFF;
      watchdog_event_datacall (opts, state, state->lastsrc, state->lasttg, state->dmr_lrrp_gps[0], 0);
      state->lastsrc = 0;
      state->lasttg = 0;
      watchdog_event_history(opts, state, 0);
      watchdog_event_current(opts, state, 0);
  }

  //following is for a continued PDU and not a response nor a trunking message
  if (sap != 61 && sap != 63) //trunking blocks, don't set address (LID)
  {
    state->lasttg = address;
    state->lastsrc = 0xFFFFFF; //none given, unless extended, so put any here for now
  }
  
}

//user or other data delivered via PDU format
void p25_decode_pdu_data(dsd_opts * opts, dsd_state * state, uint8_t * input, int len)
{

  uint8_t sap = input[1] & 0x3F;
  uint8_t pad = input[7] & 0x1F;
  uint8_t offset = input[9] & 0x3F; UNUSED(offset); //determine the best way to use this
  uint8_t encrypted = 0;
  int ptr = 12; //initial ptr index value past the first header

  //may need a sanity check on this value to make sure it doesn't go negative
  if (len > (12 + 4 + pad))
    len -= (12 + 4 + pad); //substract the header, crc, and padding bytes from total len value

  //debug
  fprintf (stderr, " PDU Len: %d;", len);

  //check for additional headers
  if (sap == 31) //extended address header
    p25_decode_extended_address(opts, state, input+ptr, &sap, &ptr);

  //test shows this occurs after an extended address header
  if (sap == 1) //encryption sync header
    encrypted = p25_decode_es_header(opts, state, input+ptr, &sap, &ptr, len);

  if (!encrypted)
  {

    //test if an offset value set, then take the difference between it and the ptr and and add that to the ptr
    //or perhaps, just assign the ptr to that value + 12?
    if (offset) ptr = 12 + offset;

    //now start checking for the actual message
    if (sap == 0 || sap == 4) //User Data or Packet Data (both are UDP typically, same format dmr UDP/IP data)
      decode_ip_pdu (opts, state, len+1, input+ptr);

    else if (sap == 6)
      decode_sndcp_pdu(opts, state, len+1, input+ptr);

    //NMEA Tier 1 Location Reporting w/ Supplimentary $PP25 string
    else if (sap == 48)
    {
      len += 12; //not sure how we ended up off by up to 12 on this, above negation too much?
      state->dmr_lrrp_source[state->currentslot] = state->lastsrc;
      state->dmr_lrrp_source[state->currentslot] = state->lasttg;
      uint8_t input_bits[(len+1)*8];
      memset(input_bits, 0, sizeof(input_bits));
      unpack_byte_array_into_bit_array(input, input_bits, len);
      fprintf (stderr, "\n ");
      nmea_sentence_checker(opts, state, input_bits+ptr*8, state->currentslot, len*8);
    }

    // else //default catch all (debug only)
    // {
    //   if (len > ptr)
    //     utf8_to_text(state, 0, len-ptr+1, input+ptr);
    //   else utf8_to_text(state, 0, len+1, input+ptr);
    // }
  }
  else
  {
    fprintf (stderr, " Encrypted PDU;");
  }

  //watchdog the data call and make it push to event history
  watchdog_event_datacall (opts, state, state->lastsrc, state->lasttg, state->dmr_lrrp_gps[0], 0);
  state->lastsrc = 0;
  state->lasttg = 0;
  watchdog_event_history(opts, state, 0);
  watchdog_event_current(opts, state, 0);

}