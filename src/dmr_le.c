/*-------------------------------------------------------------------------------
 * dmr_le.c
 * DMR Late Entry MI Fragment Assembly, Procesing, and related Alg functions
 *
 * LWVMOBILE
 * 2022-12 DSD-FME Florida Man Edition
 *-----------------------------------------------------------------------------*/

#include "dsd.h"

static unsigned long long int next_iv_32[2] = {0,0};
static unsigned long long int next_iv_64[2] = {0,0};

//gather ambe_fr mi fragments for processing
void dmr_late_entry_mi_fragment (dsd_opts * opts, dsd_state * state, uint8_t vc, uint8_t ambe_fr[4][24], uint8_t ambe_fr2[4][24], uint8_t ambe_fr3[4][24])
{

  uint8_t slot = state->currentslot;

  //collect our fragments and place them into storage
  state->late_entry_mi_fragment[slot][vc][0] = (uint64_t)ConvertBitIntoBytes(&ambe_fr[3][0], 4);
  state->late_entry_mi_fragment[slot][vc][1] = (uint64_t)ConvertBitIntoBytes(&ambe_fr2[3][0], 4);
  state->late_entry_mi_fragment[slot][vc][2] = (uint64_t)ConvertBitIntoBytes(&ambe_fr3[3][0], 4);

  if (vc == 6) dmr_late_entry_mi (opts, state);

}

void dmr_late_entry_mi (dsd_opts * opts, dsd_state * state)
{
  UNUSED(opts);

  uint8_t slot = state->currentslot;
  int i, j;
  int g[3];
  unsigned char mi_go_bits[24];

  uint64_t mi_test = 0;
  uint64_t go_test = 0;
  uint64_t mi_corrected = 0;
  uint64_t go_corrected = 0;

  uint8_t mi_bits[36];
  memset (mi_bits, 0, sizeof(mi_bits));
  uint8_t mi_crc_cmp = 0;
  uint8_t mi_crc_ext = 1;
  uint8_t mi_crc_ok = 0;

  mi_test = (state->late_entry_mi_fragment[slot][1][0] << 32L) | (state->late_entry_mi_fragment[slot][2][0] << 28) | (state->late_entry_mi_fragment[slot][3][0] << 24) |
            (state->late_entry_mi_fragment[slot][1][1] << 20) | (state->late_entry_mi_fragment[slot][2][1] << 16) | (state->late_entry_mi_fragment[slot][3][1] << 12) |
            (state->late_entry_mi_fragment[slot][1][2] << 8)  | (state->late_entry_mi_fragment[slot][2][2] << 4)  | (state->late_entry_mi_fragment[slot][3][2] << 0);

  go_test = (state->late_entry_mi_fragment[slot][4][0] << 32L) | (state->late_entry_mi_fragment[slot][5][0] << 28) | (state->late_entry_mi_fragment[slot][6][0] << 24) |
            (state->late_entry_mi_fragment[slot][4][1] << 20) | (state->late_entry_mi_fragment[slot][5][1] << 16) | (state->late_entry_mi_fragment[slot][6][1] << 12) |
            (state->late_entry_mi_fragment[slot][4][2] << 8)  | (state->late_entry_mi_fragment[slot][5][2] << 4)  | (state->late_entry_mi_fragment[slot][6][2] << 0);

  for (j = 0; j < 3; j++)
  {
    for (i = 0; i < 12; i++)
    {
      mi_go_bits[i] = (( mi_test << (i+j*12) ) & 0x800000000) >> 35;
      mi_go_bits[i+12] = (( go_test << (i+j*12) ) & 0x800000000) >> 35;
    }
    //execute golay decode and assign pass or fail to g
    if ( Golay_24_12_decode(mi_go_bits) ) g[j] = 1;
    else g[j] = 0;

    for (i = 0; i < 12; i++)
    {
      mi_corrected = mi_corrected << 1;
      mi_corrected |= mi_go_bits[i];
      go_corrected = go_corrected << 1;
      go_corrected |= mi_go_bits[i+12];
      //manipulate for crc check
      mi_bits[i+(j*12)] = mi_go_bits[i];
    }
  }

  unsigned long long int mi_final = 0;
  mi_final = (mi_corrected >> 4) & 0xFFFFFFFF;

  mi_crc_ext = (uint8_t)ConvertBitIntoBytes(&mi_bits[32], 4);
  mi_crc_cmp = crc4(mi_bits, 32);
  if (mi_crc_ext == mi_crc_cmp)
    mi_crc_ok = 1;

  //debug -- working now
  // fprintf (stderr, " LE MI: %09llX; CRC EXT: %X; CRC CMP: %X; \n", mi_corrected, mi_crc_ext, mi_crc_cmp);

  if (g[0] && g[1] && g[2])
  {

    if (mi_crc_ok == 1 && state->hota_enc_check == 1)
    {
      fprintf (stderr, "%s", KCYN);
      fprintf (stderr, " Slot %d DMRA EP Potential;", slot+1);
      
      unsigned long long int temp_iv = mi_final;

      //Reverse Potential IV for both 32-bit and 128-bit to show the IV
      //that may have been carried by the PI header or last superframe
      uint8_t iv_a[16]; memset(iv_a, 0, sizeof(iv_a));
      uint8_t iv_d[16]; memset(iv_d, 0, sizeof(iv_d));
      for (int i = 0; i < 4; i++)
      {
        iv_a[i] = (mi_final >> (24-(i*8))) & 0xFF;
        iv_d[i] = (mi_final >> (24-(i*8))) & 0xFF;
      }
      fprintf (stderr, "\n ");
      reverse_lfsr_32a_to_len(iv_a, 32);
      fprintf (stderr, " ");
      reverse_lfsr_32d_to_len(iv_d, 32);
      fprintf (stderr, "\n");

      if (next_iv_64[slot] != 0 && mi_final == next_iv_64[slot])
      {
        //probably safe to assume AES-256 if its DMRA specific
        fprintf (stderr, " DMRA AES 128-bit IV detected;");
        state->forced_alg_id = 0x25;
        if (slot == 0 && state->payload_mi == 0)
        {
          fprintf (stderr, "\n");
          state->payload_algid = 0x25;
          state->payload_keyid = 0xFF;
          state->payload_mi = mi_final;
          state->dmr_so = 0x40;
          LFSR128d(state);
        }
          
        else if (slot == 1 && state->payload_miR == 0)
        {
          fprintf (stderr, "\n");
          state->payload_algidR = 0x25;
          state->payload_keyidR = 0xFF;
          state->payload_miR = mi_final;
          state->dmr_soR = 0x40;
          LFSR128d(state);
        }
          
      }
      if (next_iv_32[slot] != 0 && mi_final == next_iv_32[slot])
      {
        //only DMRA RC4 uses this tap configuration
        fprintf (stderr, " DMRA RC4 32-bit IV detected;");
        state->forced_alg_id = 0x21;
        if (slot == 0 && state->payload_mi == 0)
        {
          fprintf (stderr, "\n");
          state->payload_algid = 0x21;
          state->payload_keyid = 0xFF;
          state->payload_mi = mi_final;
          state->dmr_so = 0x40;
          LFSR(state);
        }
          
        else if (slot == 1 && state->payload_miR == 0)
        {
          fprintf (stderr, "\n");
          state->payload_algidR = 0x21;
          state->payload_keyidR = 0xFF;
          state->payload_miR = mi_final;
          state->dmr_soR = 0x40;
          LFSR(state);
        }
      }

      //AES taps to next embedded value
      for(int cnt = 0; cnt < 32; cnt++)
      {
        unsigned long long int bit = ( (temp_iv >> 31) ^ (temp_iv >> 21) ^ (temp_iv >> 1) ^ (temp_iv >> 0) ) & 0x1;
        temp_iv = (temp_iv << 1) | bit;
      }
      next_iv_64[slot] = temp_iv & 0xFFFFFFFF;

      //RC4 taps to next embedded value
      temp_iv = mi_final;
      for(int cnt = 0; cnt < 32; cnt++)
      {
        unsigned long long int bit = ( (temp_iv >> 31) ^ (temp_iv >> 3) ^ (temp_iv >> 1) ) & 0x1;
        temp_iv = (temp_iv << 1) | bit;
      }
      next_iv_32[slot] = temp_iv & 0xFFFFFFFF;

      fprintf (stderr, "\n");
      fprintf (stderr, "%s", KNRM);

    }

    if (slot == 0 && state->payload_algid != 0 && state->payload_algid != 0x26)
    {
      if (state->payload_mi != mi_final)
      {
        fprintf (stderr, "%s", KCYN);
        fprintf (stderr, " Slot 1 PI/LFSR and Late Entry MI Mismatch - %08llX : %08llX ", state->payload_mi, mi_final);
        if (mi_crc_ok == 1) state->payload_mi = mi_final;
        if (mi_crc_ok == 1) fprintf (stderr, "(CRC OK)");
        else fprintf (stderr, "(CRC ERR)");
        fprintf (stderr, "\n");
        fprintf (stderr, "%s", KNRM);
      }

      //run expansions afterwards, or le verification won't match up properly

      //DES1
      if (state->payload_algid == 0x22)
      {
        LFSR64 (state);
        fprintf (stderr, "\n");
      }

      //AES-128 or AES-256
      if (state->payload_algid == 0x24 || state->payload_algid == 0x25)
      {
        LFSR128d (state);
        fprintf (stderr, "\n");
      }

    }
    if (slot == 1 && state->payload_algidR != 0 && state->payload_algidR != 0x26)
    {
      if (state->payload_miR != mi_final)
      {
        fprintf (stderr, "%s", KCYN);
        fprintf (stderr, " Slot 2 PI/LFSR and Late Entry MI Mismatch - %08llX : %08llX ", state->payload_miR, mi_final);
        if (mi_crc_ok == 1) state->payload_miR = mi_final;
        if (mi_crc_ok == 1) fprintf (stderr, "(CRC OK)");
        else fprintf (stderr, "(CRC ERR)");
        fprintf (stderr, "\n");
        fprintf (stderr, "%s", KNRM);
      }

      //run expansions afterwards, or le verification won't match up properly

      //DES1
      if (state->payload_algidR == 0x22)
      {
        LFSR64 (state);
        fprintf (stderr, "\n");
      }

      //AES-128 or AES-256
      if (state->payload_algidR == 0x24 || state->payload_algidR == 0x25)
      {
        LFSR128d (state);
        fprintf (stderr, "\n");
      }

    }

  }

  //run LFSR even if golay fails
  else if (slot == 0 && state->payload_algid != 0)
  {
    //DES1
    if (state->payload_algid == 0x22)
    {
      LFSR64 (state);
      fprintf (stderr, "\n");
    }

    //AES-128 or AES-256
    if (state->payload_algid == 0x24 || state->payload_algid == 0x25)
    {
      LFSR128d (state);
      fprintf (stderr, "\n");
    }
  }
  else if (slot == 1 && state->payload_algidR != 0)
  {
    //DES1
    if (state->payload_algidR == 0x22)
    {
      LFSR64 (state);
      fprintf (stderr, "\n");
    }

    //AES-128 or AES-256
    if (state->payload_algidR == 0x24 || state->payload_algidR == 0x25)
    {
      LFSR128d (state);
      fprintf (stderr, "\n");
    }
  }


}

void dmr_alg_refresh (dsd_opts * opts, dsd_state * state)
{
  UNUSED(opts);

  if (state->currentslot == 0)
  {
    state->dropL = 256;

    if (state->K1 != 0)
    {
      state->DMRvcL = 0;
    }

    if (state->payload_algid == 0x20)
      state->DMRvcL = 0;

    if (state->payload_algid == 0x21)
    {
      LFSR (state);
      fprintf (stderr, "\n");
    }

    //LFSR64/128 carried out after LE verification in order to keep it from constantly resetting the MI to the previous value

    if (state->payload_algid == 0x02)
    {
      state->DMRvcL = 0;
      //LFSR already calculated, just dump it now
      fprintf (stderr, "%s", KYEL);
      fprintf (stderr, " Slot 1");
      fprintf (stderr, " DMR PI C- ALG ID: %02X; KEY ID: %02X;", state->payload_algid, state->payload_keyid);
      fprintf (stderr, " MI(40): %010llX;", state->payload_mi);
      fprintf (stderr, " Hytera Enhanced;");
      fprintf (stderr, "%s\n", KNRM);
    }

    if ((state->payload_algid & 0xF0) == 0x30) //any kirisun 0x3X alg
    {
      uint8_t alg = state->payload_algid;
      state->DMRvcL = 0;
      state->payload_mi = kirisun_lfsr(state->payload_mi);
      fprintf (stderr, "%s", KYEL);
      fprintf (stderr, " Slot 1");
      fprintf (stderr, " DMR PI C- ALG ID: %02X; KEY ID: %02X;", alg, state->payload_keyid);
      fprintf (stderr, " MI(32): %08llX;", state->payload_mi);
      fprintf (stderr, " Kirisun ");
      if (alg == 0x31)
        fprintf (stderr, "Reinforced ");
      else if (alg == 0x32)
        fprintf (stderr, "Low ");
      else if (alg == 0x33)
        fprintf (stderr, "Middle ");
      else if (alg == 0x34)
        fprintf (stderr, "High ");
      else if (alg == 0x35)
        fprintf (stderr, "Enhanced ");
      else if (alg == 0x36)
        fprintf (stderr, "Advanced ");
      else if (alg == 0x37)
        fprintf (stderr, "Universal ");
      else if (alg == 0x38)
        fprintf (stderr, "Strengthened ");
      else if (alg == 0x39)
        fprintf (stderr, "Top ");
      else if (alg == 0x3A)
        fprintf (stderr, "Ultra ");
      fprintf (stderr, "Encryption;");
      fprintf (stderr, "%s\n", KNRM);
    }

  }
  if (state->currentslot == 1)
  {
    state->dropR = 256;

    if (state->K1 != 0)
    {
      state->DMRvcR = 0;
    }

    if (state->payload_algidR == 0x20)
      state->DMRvcR = 0;

    if (state->payload_algidR == 0x21)
    {
      LFSR (state);
      fprintf (stderr, "\n");
    }

    //LFSR64/128 carried out after LE verification in order to keep it from constantly resetting the MI to the previous value

    if (state->payload_algidR == 0x02)
    {
      state->DMRvcR = 0;
      //LFSR already calculated, just dump it now
      fprintf (stderr, "%s", KYEL);
      fprintf (stderr, " Slot 2");
      fprintf (stderr, " DMR PI C- ALG ID: %02X; KEY ID: %02X;", state->payload_algidR, state->payload_keyidR);
      fprintf (stderr, " MI(40): %010llX;", state->payload_miR);
      fprintf (stderr, " Hytera Enhanced;");
      fprintf (stderr, "%s\n", KNRM);
    } 

    if ((state->payload_algidR & 0xF0) == 0x30) //any 0x3X alg
    {
      uint8_t alg = state->payload_algidR;
      state->DMRvcR = 0;
      state->payload_miR = kirisun_lfsr(state->payload_miR);
      fprintf (stderr, "%s", KYEL);
      fprintf (stderr, " Slot 2");
      fprintf (stderr, " DMR PI C- ALG ID: %02X; KEY ID: %02X;", alg, state->payload_keyidR);
      fprintf (stderr, " MI(32): %08llX;", state->payload_miR);
      fprintf (stderr, " Kirisun ");
      if (alg == 0x31)
        fprintf (stderr, "Reinforced ");
      else if (alg == 0x32)
        fprintf (stderr, "Low ");
      else if (alg == 0x33)
        fprintf (stderr, "Middle ");
      else if (alg == 0x34)
        fprintf (stderr, "High ");
      else if (alg == 0x35)
        fprintf (stderr, "Enhanced ");
      else if (alg == 0x36)
        fprintf (stderr, "Advanced ");
      else if (alg == 0x37)
        fprintf (stderr, "Universal ");
      else if (alg == 0x38)
        fprintf (stderr, "Strengthened ");
      else if (alg == 0x39)
        fprintf (stderr, "Top ");
      else if (alg == 0x3A)
        fprintf (stderr, "Ultra ");
      fprintf (stderr, "Encryption;");
      fprintf (stderr, "%s\n", KNRM);
    }

  }

}

void dmr_alg_reset (dsd_opts * opts, dsd_state * state)
{
  UNUSED(opts);

  state->dropL = 256;
  state->dropR = 256;
  state->DMRvcL = 0;
  state->DMRvcR = 0;
  // state->payload_miP = 0; //running these clears out before we can create a new keystream
  // state->payload_miN = 0; //running these clears out before we can create a new keystream
}

//handle Single Burst (Voice Burst F) or Reverse Channel Signalling
void dmr_sbrc (dsd_opts * opts, dsd_state * state, uint8_t power)
{
  int i;
  uint8_t slot = state->currentslot;
  uint8_t sbrc_interleaved[32];
  uint8_t sbrc_return[32];
  uint8_t sbrc_retcrc[32]; //crc significant bits of the return for SB
  memset (sbrc_interleaved, 0, sizeof(sbrc_interleaved));
  memset (sbrc_return, 0, sizeof(sbrc_return));
  memset (sbrc_retcrc, 0, sizeof(sbrc_retcrc));
  uint32_t irr_err = 0;
  uint32_t sbrc_hex = 0;
  uint16_t crc_extracted = 7777;
  uint16_t crc_computed = 9999;
  uint8_t crc7_okay = 0; //RC
  uint8_t crc3_okay = 0; //TXI
  uint8_t txi = 0; //SEE: https://patents.google.com/patent/US8271009B2
  UNUSED(txi);

  //NOTE: Any previous mentions to Cap+ in this area may have been in error,
  //The signalling observed here was actually TXI information, not Cap+ Specifically

  //check to see if this a TXI system
  if (slot == 0 && state->dmr_so & 0x20)  txi = 1;
  if (slot == 1 && state->dmr_soR & 0x20) txi = 1;

  // 9.3.2 Pre-emption and power control Indicator (PI)
  // 0 - The embedded signalling carries information associated to the same logical channel or the Null embedded message
  // 1 - The embedded signalling carries RC information associated to the other logical channel

  for(i = 0; i < 32; i++) sbrc_interleaved[i] = state->dmr_embedded_signalling[slot][5][i + 8];

  //decrypt for Hytera OTA Encryption w/ loaded key
  if (state->hota_key_loaded && state->hota_sbrc_idx1[state->currentslot] == -1)
    hytera_ota_search_sb_rc(state, sbrc_interleaved, power);
  if (state->hota_key_loaded)
    hytera_ota_decrypt_sb_rc(state, sbrc_interleaved);

  //power == 0 should be single burst
  if (power == 0) irr_err = BPTC_16x2_Extract_Data(sbrc_interleaved, sbrc_return, 0);
  //power == 1 should be reverse channel -- still need to check the interleave inside of BPTC
  if (power == 1) irr_err = BPTC_16x2_Extract_Data(sbrc_interleaved, sbrc_return, 1);
  //bad emb burst, never set a valid power indicator value (probably 9)
  if (power > 1) goto SBRC_END;

  //Hytera OTA
  if (irr_err && state->hota_key_loaded && state->hota_sbrc_idx2[state->currentslot] == -1)
  {
    state->hota_sbrc_idx1[state->currentslot] = -1;
    state->hota_sbrc_idx2[state->currentslot] = -1;
    fprintf (stderr, "%s \n", KRED);
    fprintf (stderr, " SLOT %d ", slot+1);
    fprintf (stderr, "SB_RC Missing IDX; Encrypted;");
    fprintf (stderr, "%s\n", KNRM);
    goto SBRC_END;
  }
  else if (irr_err && state->hota_key_loaded && state->hota_sbrc_idx2[state->currentslot] != -1)
  {
    state->hota_sbrc_idx1[state->currentslot] = -1;
    state->hota_sbrc_idx2[state->currentslot] = -1;
    fprintf (stderr, "%s \n", KRED);
    fprintf (stderr, " SLOT %d ", slot+1);
    fprintf (stderr, "SB_RC Incorrect IDX or FEC Errors; Encrypted;");
    fprintf (stderr, "%s\n", KNRM);
    goto SBRC_END;
  }
  else if (state->hota_enc_check)
  {
    fprintf (stderr, "%s \n", KRED);
    fprintf (stderr, " SLOT %d ", slot+1);
    fprintf (stderr, "SB_RC Encrypted;");
    fprintf (stderr, "%s\n", KNRM);
    goto SBRC_END;
  }

  //arrange the return for proper order for the crc3 check
  for (i = 0; i < 8; i++) sbrc_retcrc[i] = sbrc_return[i+3];

  //RC Channel CRC 7 Mask = 0x7A; CRC bits are used as privacy indicators on
  //Single Voice Burst F (see below), other moto values seem to exist there as well -- See TXI patent
  if (power == 1) //RC
  {
    crc_extracted = 0;
    for (i = 0; i < 7; i++)
    {
      crc_extracted = crc_extracted << 1;
      crc_extracted = crc_extracted | sbrc_return[i+4];
    }
    crc_extracted = crc_extracted ^ 0x7A;
    crc_computed = crc7((uint8_t *) sbrc_return, 4); //#187 fix
    if (crc_extracted == crc_computed) crc7_okay = 1;
  }
  else //if (txi == 1) //if TXI -- but TXI systems also carry the non-crc protected ENC identifiers
  {
    crc_extracted = 0;
    for (i = 0; i < 3; i++)
    {
      crc_extracted = crc_extracted << 1;
      crc_extracted = crc_extracted | sbrc_return[i]; //first 3 most significant bits
    }
    crc_computed = crc3((uint8_t *) sbrc_retcrc, 8); //working now seems consistent as well
    if (crc_extracted == crc_computed) crc3_okay = 1;
    // fprintf (stderr, " CRC EXT %02X, CRC CMP %02X", crc_extracted, crc_computed);
  }
  // else //crc_okay = 0; //CRC invalid / not available when is ENC Identifiers (I really hate that)

  for(i = 0; i < 11; i++)
  {
    sbrc_hex = sbrc_hex << 1;
    sbrc_hex |= sbrc_return[i] & 1;
  }

  if (opts->payload == 1) //hide the sb/rc behind the payload printer, won't be useful to most people
  {
    fprintf (stderr, "%s", KCYN);
    if (power == 0) fprintf (stderr, " SB: ");
    if (power == 1) fprintf (stderr, " RC: ");
    for(i = 0; i < 11; i++)
      fprintf (stderr, "%d", sbrc_return[i]);
    fprintf (stderr, " - %03X; ", sbrc_hex);
    fprintf (stderr, "%s", KNRM);

    // if (crc_okay == 0) //forego this since the crc can vary or not be used at all
    // {
    //   fprintf (stderr, "%s", KRED);
    //   fprintf (stderr, " (CRC ERR)");
    //   fprintf (stderr, "%s", KNRM);
    //   fprintf (stderr, " CRC EXT %02X, CRC CMP %02X", crc_extracted, crc_computed);
    // }

    fprintf (stderr, "\n");
  }

  uint8_t sbrc_opcode = sbrc_hex & 0x7; //opcode and alg the same bits, but the alg is present when CRC is bad (I know they are limited on bits, but I hate that idea)
  uint8_t alg = sbrc_hex & 0x7; //SEE: https://patents.google.com/patent/EP2347540B1/en
  uint8_t key = (sbrc_hex >> 3) & 0xFF;
  uint8_t txi_delay = (sbrc_hex >> 3) & 0x1F; //middle five are the 'delay' value on a TXI system

  //Note: AES-256 Key 1 will pass a CRC3 due to its bit arrangement vs the CRC poly 1101
  // if (irr_err == 0 && sbrc_hex = 0xD) crc3_okay = 0; //SB: 00000001101

  //NOTE: on above, I belive that we need to check by opcode as well, as a CRC3 can have multiple collisions
  //so we need to exclude op/alg 0 and 3 from the check (does algID 0x03/0x23 even exist?)

  //Kirisun
  if (opts->dmr_le == 3)
  {
    if (irr_err != 0)
    {
      uint32_t sbrcpl = 0;
      for(i = 0; i < 32; i++)
      {
        sbrcpl = sbrcpl << 1;
        sbrcpl |= sbrc_interleaved[i] & 1;
      }
      if (opts->payload == 0) fprintf (stderr, "\n");
      fprintf (stderr, "%s SLOT %d SB/RC (FEC ERR) E:%d; I:%08X D:%03X; %s ", KRED, slot+1, irr_err, sbrcpl, sbrc_hex, KNRM);
      if (opts->payload == 1) fprintf (stderr, "\n");
    }
    else if (irr_err == 0 && sbrc_hex != 0) //older firmware had sbrc_hex 0x5F1, and 0x5E1 instead
    {
      fprintf (stderr, "\n");
      fprintf (stderr, "%s", KCYN);
      fprintf (stderr, " Slot %d", state->currentslot+1);
      fprintf (stderr, " DMR LE SB Kirisun");

      //Newer Samples and/or updated firmware seem to do this with actual key values
      uint8_t alg = sbrc_hex >> 7;

      if (alg != 0xB)
      {
        fprintf (stderr, " ALG: %02X;", alg+0x30);
        uint8_t kid = (sbrc_hex >> 3) & 0xF;
        fprintf (stderr, " KID: %02X;", kid);
        uint8_t unk = sbrc_hex & 0x7;
        fprintf (stderr, " LOW3: %X;", unk);

        if (state->currentslot == 0)
        {
          if (state->payload_algid == 0 && state->dmr_so & 0x40)
            state->payload_algid = alg+0x30;
        }
        else
        {
          if (state->payload_algidR == 0  && state->dmr_soR & 0x40)
            state->payload_algidR = alg+0x30;
        }
      }

      fprintf (stderr, "%s ", KNRM);

    }
  }

  if (opts->dmr_le == 1)
  {
    if (irr_err != 0)
    {
      uint32_t sbrcpl = 0;
      for(i = 0; i < 32; i++)
      {
        sbrcpl = sbrcpl << 1;
        sbrcpl |= sbrc_interleaved[i] & 1;
      }
      if (opts->payload == 0) fprintf (stderr, "\n");
      fprintf (stderr, "%s SLOT %d SB/RC (FEC ERR) E:%d; I:%08X D:%03X; %s ", KRED, slot+1, irr_err, sbrcpl, sbrc_hex, KNRM);
      if (opts->payload == 1) fprintf (stderr, "\n");
    }
    if (irr_err == 0)
    {
      if (sbrc_hex == 0 && crc7_okay == 0) ; //NULL Single Burst, do nothing (changed to allow the 0 value of RC below to trigger)

      //else if (placeholder for future conditions)
      // {
      //   placeholder for future conditions
      // }

      else if (crc7_okay == 1)
      {
        //decode the reverse channel information ETSI TS 102 361-4 V1.12.1 (2023-07) p 103 Table 6.32: MS Reverse Channel (RC) Command Information Elements
        if (opts->payload == 0) fprintf (stderr, "\n");
        fprintf (stderr, "%s", KCYN);
        sbrc_hex = sbrc_hex >> 7; //set value to its 4-bit form
        if (sbrc_hex == 0)      fprintf (stderr, " RC: Increase Power By One Step;");
        else if (sbrc_hex == 1) fprintf (stderr, " RC: Decrease Power By One Step;");
        else if (sbrc_hex == 2) fprintf (stderr, " RC: Set Power To Highest;");
        else if (sbrc_hex == 3) fprintf (stderr, " RC: Set Power To Lowest;");
        else if (sbrc_hex == 4) fprintf (stderr, " RC: Cease Transmission Command;");
        else if (sbrc_hex == 5) fprintf (stderr, " RC: Cease Transmission Request;");
        else                    fprintf (stderr, " RC: Reserved %02X;", sbrc_hex);
        fprintf (stderr, "%s", KNRM);
        // if (opts->payload == 1)
          fprintf (stderr, "\n");
      }

      //if the call is interruptable (TXI) and the crc3 is okay and TXI Opcode
      else if (crc3_okay == 1 && (sbrc_opcode == 0 || sbrc_opcode == 3) )
      {
        //opcodes -- 0 (NULL), BR Delay (3)
        if (opts->payload == 0) fprintf (stderr, "\n");
        fprintf (stderr, "%s", KCYN);
        fprintf (stderr, " TXI Op: %X -", sbrc_opcode);
        if      (sbrc_opcode == 0) fprintf (stderr, " Null; ");
        else if (sbrc_opcode == 3)
        {
          if (txi_delay != 0)
            fprintf (stderr, " BR Delay: %d - %d ms;", txi_delay, txi_delay * 30); //could also indicate number of superframes until next VC6 pre-emption
          else fprintf (stderr, "BR Delay: Irrelevant / Send at any time;");

          //alignment of inbound backwards channel and outbound burst
          if (txi_delay == 2) fprintf (stderr, " SF3, Burst E;"); //E is inbound
          if (txi_delay == 4) fprintf (stderr, " SF3, Burst D;"); //D is inbound
          if (txi_delay == 6) fprintf (stderr, " SF3, Burst C;"); //C is inbound
          if (txi_delay == 8) fprintf (stderr, " SF3, Burst B;"); //B is inbound
        }
        else fprintf (stderr, " Unk; ");
        fprintf (stderr, "%s", KNRM);

        if (opts->payload == 1) fprintf (stderr, "\n"); //only during payload

      }

      else if (sbrc_opcode != 0 && sbrc_opcode != 3) //all that should be left in this field is the potential ENC identifiers
      {

        if (slot == 0) //may not need the state->errs anymore //&& state->errs < 3
        {
          if (state->dmr_so & 0x40 && key != 0 && alg != 0)
          {
            //if we aren't forcing a particular alg or privacy key set
            if (state->forced_alg_id == 0)
            {
              fprintf (stderr, "\n");
              fprintf (stderr, "%s", KCYN);
              fprintf (stderr, " Slot 1");
              fprintf (stderr, " DMR LE SB ALG ID: %02X; KEY ID: %02X;", alg + 0x20, key);
              if (alg == 1) fprintf (stderr, " RC4;");
              if (alg == 2) fprintf (stderr, " DES;");
              if (alg == 4) fprintf (stderr, " AES128;");
              if (alg == 5) fprintf (stderr, " AES256;");
              if (alg == 6) fprintf (stderr, " Caltta BP");
              fprintf (stderr, "%s ", KNRM);
              if (opts->payload == 1) fprintf (stderr, "\n");
              if (state->payload_keyid != key)
                state->payload_keyid = key;
              if (state->payload_algid != alg)
                state->payload_algid = alg + 0x20; //assuming DMRA approved alg values (moto patent)
            }

          }
        }

        if (slot == 1) //may not need the state->errs anymore //&& state->errsR < 3
        {
          if (state->dmr_soR & 0x40 && key != 0 && alg != 0)
          {
            //if we aren't forcing a particular alg or privacy key set
            if (state->forced_alg_id == 0)
            {
              fprintf (stderr, "\n");
              fprintf (stderr, "%s", KCYN);
              fprintf (stderr, " Slot 2");
              fprintf (stderr, " DMR LE SB ALG ID: %02X; KEY ID: %02X;", alg + 0x20, key);
              if (alg == 1) fprintf (stderr, " RC4;");
              if (alg == 2) fprintf (stderr, " DES;");
              if (alg == 4) fprintf (stderr, " AES128;");
              if (alg == 5) fprintf (stderr, " AES256;");
              if (alg == 6) fprintf (stderr, " Caltta BP");
              fprintf (stderr, "%s ", KNRM);
              if (opts->payload == 1) fprintf (stderr, "\n");
              if (state->payload_keyidR != key)
                state->payload_keyidR = key;
              if (state->payload_algidR != alg)
                state->payload_algidR = alg + 0x20; //assuming DMRA approved alg values (moto patent)
            }

          }
        }

      }

    }
  }

  SBRC_END:

  //'DSP' output to file -- SB and RC
  if (opts->use_dsp_output == 1)
  {
    FILE * pFile; //file pointer
    pFile = fopen (opts->dsp_out_file, "a");
    if (pFile != NULL)
    {
      fprintf (pFile, "\n%d 99 ", slot+1); //'99' is SB and RC designation value
      for (i = 0; i < 12; i++) //48 bits (includes CC, PPI, LCSS, and QR)
      // for (i = 2; i < 10; i++) //32 bits (only SB/RC Data and its PC/H)
      {
        uint8_t sbrc_nib = (state->dmr_embedded_signalling[slot][5][(i*4)+0] << 3) | (state->dmr_embedded_signalling[slot][5][(i*4)+1] << 2) | (state->dmr_embedded_signalling[slot][5][(i*4)+2] << 1) | (state->dmr_embedded_signalling[slot][5][(i*4)+3] << 0);
        fprintf (pFile, "%X", sbrc_nib);
      }
      fclose (pFile);
    }
  }

}

uint8_t crc3(uint8_t bits[], unsigned int len)
{
  uint8_t crc=0;
  unsigned int K = 3;
  //x^3+x+1
  uint8_t poly[4] = {1,1,0,1};
  uint8_t buf[256];
  if (len+K > sizeof(buf)) {
    return 0;
  }
  memset (buf, 0, sizeof(buf));
  for (unsigned int i=0; i<len; i++){
    buf[i] = bits[i];
  }
  for (unsigned int i=0; i<len; i++)
    if (buf[i])
      for (unsigned int j=0; j<K+1; j++)
        buf[i+j] ^= poly[j];
  for (unsigned int i=0; i<K; i++){
    crc = (crc << 1) + buf[len + i];
  }
  return crc;
}

uint8_t crc4(uint8_t bits[], unsigned int len)
{
  uint8_t crc=0;
  unsigned int K = 4;
  //x^4+x+1
  uint8_t poly[5] = {1,0,0,1,1};
  uint8_t buf[256];
  if (len+K > sizeof(buf)) {
    return 0;
  }
  memset (buf, 0, sizeof(buf));
  for (unsigned int i=0; i<len; i++){
    buf[i] = bits[i];
  }
  for (unsigned int i=0; i<len; i++)
    if (buf[i])
      for (unsigned int j=0; j<K+1; j++)
        buf[i+j] ^= poly[j];
  for (unsigned int i=0; i<K; i++){
    crc = (crc << 1) + buf[len + i];
  }
  return crc ^ 0xF; //invert
}
