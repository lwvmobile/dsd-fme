/*-------------------------------------------------------------------------------
 * p25_lcw.c
 * P25p1 Link Control Word Decoding
 *
 * LWVMOBILE
 * 2023-05 DSD-FME Florida Man Edition
 *-----------------------------------------------------------------------------*/

#include "dsd.h"

//new p25_lcw function here -- TIA-102.AABF-D LCW Format Messages (if anybody wants to fill the rest out)
void p25_lcw (dsd_opts * opts, dsd_state * state, uint8_t LCW_bits[], uint8_t irrecoverable_errors)
{
  UNUSED(irrecoverable_errors);

  uint8_t lc_format = (uint8_t)ConvertBitIntoBytes(&LCW_bits[0], 8);  //format
  uint8_t lc_opcode = (uint8_t)ConvertBitIntoBytes(&LCW_bits[2], 6);  //opcode portion of format
  uint8_t lc_mfid   = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);  //mfid
  uint8_t lc_svcopt = (uint8_t)ConvertBitIntoBytes(&LCW_bits[16], 8); //service options
  uint8_t lc_pf = LCW_bits[0]; //protect flag
  uint8_t lc_sf = LCW_bits[1]; //Implicit / Explicit MFID Format
  UNUSED2(lc_opcode, lc_sf);

  if (lc_pf == 1) //check the protect flag -- if set, its an encrypted lcw
  {
    fprintf (stderr, "%s",KRED);
    fprintf (stderr, " LCW Protected ");
    fprintf (stderr, "%s",KNRM);
  }

  if (lc_pf == 0) //not protected/encrypted lcw
  {

    if (opts->payload == 1) fprintf (stderr, " LCW");

    //check to see if we need to run these as MFID 0 or 1 only (standard)
    if (lc_mfid == 0 || lc_mfid == 1) //lc_mfid == 0
    {

      //check the service options on applicable formats
      if (lc_format == 0x4A || lc_format == 0x46 || lc_format == 0x45
          || lc_format == 0x44 || lc_format == 0x03 || lc_format == 0x00)
      {

        if (lc_svcopt & 0x80) fprintf (stderr, " Emergency");
        if (lc_svcopt & 0x40) fprintf (stderr, " Encrypted");

        if (opts->payload == 1) //hide behind payload due to len
        {
          if (lc_svcopt & 0x20) fprintf (stderr, " Duplex");
          if (lc_svcopt & 0x10) fprintf (stderr, " Packet");
          else fprintf (stderr, " Circuit");
          if (lc_svcopt & 0x8) fprintf (stderr, " R"); //reserved bit is on
          fprintf (stderr, " Priority %d", lc_svcopt & 0x7); //call priority
        }
      }

      if (lc_format == 0x00)
      {
        fprintf (stderr, " Group Voice Channel User");
        uint8_t res    = (uint8_t)ConvertBitIntoBytes(&LCW_bits[24], 7);
        uint8_t explicit = LCW_bits[24]; //explicit source id required == 1, full SUID on seperate LCW
        uint16_t group = (uint16_t)ConvertBitIntoBytes(&LCW_bits[32], 16);
        uint32_t source = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
        fprintf (stderr, " - Group %d Source %d", group, source);
        UNUSED2(res, explicit);
        state->gi[0] = 0;
        state->dmr_so = lc_svcopt; //test to make sure no random issues

        //don't set this when zero, annoying blink occurs in ncurses
        if (group != 0)
          state->lasttg = group;
        // if (source != 0) //disable now with new event history, if same src next ptt, then it will capture all of them as individual event items
          state->lastsrc = source;

        sprintf (state->call_string[0], "   Group ");
        if (lc_svcopt & 0x80) strcat (state->call_string[0], " Emergency  ");
        else if (lc_svcopt & 0x40) strcat (state->call_string[0], " Encrypted  ");
        else strcat (state->call_string[0], "            ");
      }

      else if (lc_format == 0x03)
      {
        fprintf (stderr, " Unit to Unit Voice Channel User");
        uint32_t target = (uint32_t)ConvertBitIntoBytes(&LCW_bits[24], 24);
        uint32_t source = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
        fprintf (stderr, " - Target %d Source %d", target, source);

        //don't set this when zero, annoying blink occurs in ncurses
        if (target != 0)
          state->lasttg = target;
        // if (source != 0) //disable now with new event history, if same src next ptt, then it will capture all of them as individual event items
          state->lastsrc = source;
        state->gi[0] = 1;
        state->dmr_so = lc_svcopt;

        sprintf (state->call_string[0], " Private ");
        if (lc_svcopt & 0x80) strcat (state->call_string[0], " Emergency  ");
        else if (lc_svcopt & 0x40) strcat (state->call_string[0], " Encrypted  ");
        else strcat (state->call_string[0], "            ");

      }

      //TODO: Allow Tuning from Call Grants either in LDU1 or TDULC? (TDMA to p1 fallback?)
      //TODO: Allow TG Hold overrides here  either in LDU1 or TDULC?
      //NOTE: If we have an active TG hold, we really should't be here anyways
      else if (lc_format == 0x42) //is this group only, or group and private?
      {
        fprintf (stderr, " Group Voice Channel Update - ");
        uint16_t channel1 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[8], 16);
        uint16_t group1   = (uint16_t)ConvertBitIntoBytes(&LCW_bits[24], 16);
        uint16_t channel2 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[40], 16);
        uint16_t group2   = (uint16_t)ConvertBitIntoBytes(&LCW_bits[56], 16);

        if (channel1 && group1)
        {
          fprintf (stderr, "Ch: %04X TG: %d; ", channel1, group1);
          sprintf (state->active_channel[0], "Active Ch: %04X TG: %d; ", channel1, group1);
          state->last_active_time = time(NULL);
        }

        if (channel2 && group2 && group1 != group2)
        {
          fprintf (stderr, "Ch: %04X TG: %d; ", channel2, group2);
          sprintf (state->active_channel[1], "Active Ch: %04X TG: %d; ", channel2, group2);
          state->last_active_time = time(NULL);
        }

      }

      else if (lc_format == 0x44)
      {
        fprintf (stderr, " Group Voice Channel Update - Explicit");
        uint16_t group1   = (uint16_t)ConvertBitIntoBytes(&LCW_bits[24], 16);
        uint16_t channelt = (uint16_t)ConvertBitIntoBytes(&LCW_bits[40], 16);
        uint16_t channelr = (uint16_t)ConvertBitIntoBytes(&LCW_bits[56], 16);
        fprintf (stderr, "Ch: %04X TG: %d; ", channelt, group1);
        UNUSED(channelr);
      }

      else if (lc_format == 0x45)
      {
        fprintf (stderr, " Unit to Unit Answer Request");
      }

      else if (lc_format == 0x46)
      {
        fprintf (stderr, " Telephone Interconnect Voice Channel User");
      }

      else if (lc_format == 0x47)
      {
        fprintf (stderr, " Telephone Interconnect Answer Request");
      }

      else if (lc_format == 0x49)
      {
        fprintf (stderr, " Source ID Extension -");
        uint32_t nid = (uint32_t)ConvertBitIntoBytes(&LCW_bits[16], 24);
        uint32_t src = (uint32_t)ConvertBitIntoBytes(&LCW_bits[40], 24);
        fprintf (stderr, " Full SUID: %08X-%08d", nid, src);

      }

      else if (lc_format == 0x4A)
      {
        fprintf (stderr, " Unit to Unit Voice Channel User - Extended");
        uint32_t target = (uint32_t)ConvertBitIntoBytes(&LCW_bits[16], 24);
        uint32_t src   = (uint32_t)ConvertBitIntoBytes(&LCW_bits[40], 24);
        fprintf (stderr, "TGT: %d; SRC: %d; ", target, src);
        state->gi[0] = 1;
      }

      else if (lc_format == 0x50)
      {
        fprintf (stderr, " Group Affiliation Query");
      }

      else if (lc_format == 0x51)
      {
        fprintf (stderr, " Unit Registration Command");
      }

      else if (lc_format == 0x52) //wonder if anybody uses this if its deleted/obsolete
      {
        fprintf (stderr, " Unit Authentication Command - OBSOLETE");
      }

      else if (lc_format == 0x53)
      {
        fprintf (stderr, " Status Query");
      }

      else if (lc_format == 0x54)
      {
        fprintf (stderr, " Status Update");
      }

      else if (lc_format == 0x55)
      {
        fprintf (stderr, " Status Update");
      }

      else if (lc_format == 0x56)
      {
        fprintf (stderr, " Call Alert");
      }


      else if (lc_format == 0x5A)
      {
        fprintf (stderr, " Status Update - Source ID Extension Required");
      }

      else if (lc_format == 0x5C)
      {
        fprintf (stderr, " Extended Function Command - Source ID Extension Required");
      }

      else if (lc_format == 0x60)
      {
        fprintf (stderr, " System Service Broadcast");
      }

      //this PDU does not have an associated MFID, often seen on kiwi and matches its TSBK counterpart
      //its possible some of the other ones here don't as well, need to re-check all of them
      else if (lc_format == 0x61)
      {
        fprintf (stderr, " Secondary Control Channel Broadcast \n");
        uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
        uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[16], 8);
        uint16_t channel1 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[24], 16);
        uint8_t sysclass1 = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
        uint16_t channel2 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t sysclass2 = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
        long int freq1 = 0;
        long int freq2 = 0;

        fprintf (stderr, "  RFSS [%03d] SITE ID [%03d] CHAN1 [%04X] SSC [%02X] CHAN2 [%04X] SSC [%02X]", rfssid, siteid, channel1, sysclass1, channel2, sysclass2);

        freq1 = process_channel_to_freq (opts, state, channel1);
        if (channel1 != channel2)
          freq2 = process_channel_to_freq (opts, state, channel2);

        cc_scc_freq_stash(state, freq1);
        cc_scc_freq_stash(state, freq2);

        state->p2_siteid = siteid;
        state->p2_rfssid = rfssid;

      }

      else if (lc_format == 0x62)
      {
        fprintf (stderr, " Adjacent Site Status Broadcast");
        uint8_t lra = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
        uint8_t cfva = (uint8_t)ConvertBitIntoBytes(&LCW_bits[16], 4);
        uint8_t sysid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[20], 12);
        uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
        uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
        uint16_t channel = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t ssc = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
        
        fprintf (stderr, " - LRA %02X SYS %03X RFSS %d Site %d CH %04X SSC %X", lra, sysid, rfssid, siteid, channel, ssc);

        //debug print only
        // fprintf (stderr, "\n  ");
        // if (cfva & 0x8) fprintf (stderr, " Conventional");
        // if (cfva & 0x4) fprintf (stderr, " Failure Condition");
        // if (cfva & 0x2) fprintf (stderr, " Up to Date (Correct)");
        // else fprintf (stderr, " Last Known");
        if (cfva & 0x1) fprintf (stderr, " - Connection Active");
        process_channel_to_freq (opts, state, channel);
        //end debug, way too much for a simple link control line
      }

      else if (lc_format == 0x63)
      {
        fprintf (stderr, " RFSS Status Broadcast");
        //same fields as the TSBK, one octet lower (LRA in octet 1)
        uint16_t sysid = (uint16_t)ConvertBitIntoBytes(&LCW_bits[20], 12);
        uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
        uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
        uint16_t channel = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t ssc = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
        fprintf (stderr, " - SYS %03X RFSS %d Site %d CH %04X SSC %02X", sysid, rfssid, siteid, channel, ssc);
        long int freq = process_channel_to_freq (opts, state, channel);
        cc_scc_freq_stash(state, freq);
      }

      else if (lc_format == 0x64)
      {
        fprintf (stderr, " Network Status Broadcast");
        uint8_t res = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
        uint32_t wacn = (uint32_t)ConvertBitIntoBytes(&LCW_bits[16], 20);
        uint16_t sysid = (uint16_t)ConvertBitIntoBytes(&LCW_bits[36], 12);
        uint16_t channel = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t ssc = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);

        fprintf (stderr, "  WACN [%05X] SYSID [%03X] NAC [%03llX] SSC [%X]", wacn, sysid, state->p2_cc, ssc);
        if (res)
          fprintf (stderr, "RES [%X]", res);
        state->p25_cc_freq = process_channel_to_freq(opts, state, channel);

        cc_scc_freq_stash(state, state->p25_cc_freq);

      }

      else if (lc_format == 0x65)
      {
        fprintf (stderr, " Protection Parameter Broadcast - OBSOLETE");
      }


      else if (lc_format == 0x66)
      {
        fprintf (stderr, " Secondary Control Channel Broadcast - Explicit (LCSCBX) \n");
        int rfssid = (int)ConvertBitIntoBytes(&LCW_bits[8], 8);
        int siteid = (int)ConvertBitIntoBytes(&LCW_bits[16], 8);
        int channelt = (int)ConvertBitIntoBytes(&LCW_bits[24], 16);
        int channelr = (int)ConvertBitIntoBytes(&LCW_bits[40], 16);
        int sysclass = (int)ConvertBitIntoBytes(&LCW_bits[56], 8);
        int reserved = (int)ConvertBitIntoBytes(&LCW_bits[64], 8);

        fprintf (stderr, "  RFSS [%03d] SITE ID [%03d] CHAN-T [%04X] CHAN-R [%04X] SSC [%02X]", rfssid, siteid, channelt, channelr, sysclass);
        if (reserved != 0)
          fprintf (stderr, " RES [%X]", reserved);

        long int freq_tx = process_channel_to_freq (opts, state, channelt);
        long int freq_rx = process_channel_to_freq (opts, state, channelr);

        UNUSED(freq_tx);
        UNUSED(freq_rx);

        cc_scc_freq_stash(state, freq_tx); //FNE TX
        // cc_scc_freq_stash(state, freq_rx); //FNE RX

        state->p2_siteid = siteid;
        state->p2_rfssid = rfssid;
      }

      else if (lc_format == 0x67) //explicit
      {
        fprintf (stderr, " Adjacent Site Status (LCASBX)");
        uint8_t lra = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
        uint16_t channelt = (uint16_t)ConvertBitIntoBytes(&LCW_bits[16], 16);
        uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
        uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
        uint16_t channelr = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t cfva = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 4);
        fprintf (stderr, " - RFSS %d Site %d CH %04X", rfssid, siteid, channelt);
        UNUSED2(lra, channelr);

        //debug print only
        // fprintf (stderr, "\n  ");
        // fprintf (stderr, "  LRA [%02X] RFSS [%03d] SITE [%03d] CHAN-T [%04X] CHAN-R [%02X] CFVA [%X]\n  ", lra, rfssid, siteid, channelt, channelr, cfva);
        // if (cfva & 0x8) fprintf (stderr, " Conventional");
        // if (cfva & 0x4) fprintf (stderr, " Failure Condition");
        // if (cfva & 0x2) fprintf (stderr, " Up to Date (Correct)");
        // else fprintf (stderr, " Last Known");
        if (cfva & 0x1) fprintf (stderr, " - Connection Active");
        process_channel_to_freq (opts, state, channelt);
        process_channel_to_freq (opts, state, channelr);
        //end debug, way too much for a simple link control line
      }

      else if (lc_format == 0x68)
      {
        fprintf (stderr, " RFSS Status Broadcast - Explicit (LCRSBX) \n");
        uint8_t lra = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
        uint16_t channelr = (uint16_t)ConvertBitIntoBytes(&LCW_bits[16], 16);
        uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
        uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
        uint16_t channelt = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
        uint8_t sysclass = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
        fprintf (stderr, "  LRA [%02X] RFSS ID [%03d] SITE ID [%03d]\n  CHAN-T [%04X] CHAN-R [%02X] SSC [%02X] ", lra, rfssid, siteid, channelt, channelr, sysclass);
        long int freq = process_channel_to_freq (opts, state, channelt);
        process_channel_to_freq (opts, state, channelr);

        state->p2_siteid = siteid;
        state->p2_rfssid = rfssid;

        cc_scc_freq_stash(state, freq);
      }

      else if (lc_format == 0x69)
      {
        fprintf (stderr, " Network Status Broadcast - Explicit (LCNSBX) \n");

        uint32_t wacn = (uint32_t)ConvertBitIntoBytes(&LCW_bits[8], 20);
        uint16_t sysid = (uint16_t)ConvertBitIntoBytes(&LCW_bits[28], 12);
        uint16_t channelt = (uint16_t)ConvertBitIntoBytes(&LCW_bits[40], 16);
        uint16_t channelr = (uint16_t)ConvertBitIntoBytes(&LCW_bits[56], 16);

        fprintf (stderr, "  WACN [%05X] SYSID [%03X] NAC [%03llX]", wacn, sysid, state->p2_cc);
        state->p25_cc_freq = process_channel_to_freq(opts, state, channelt);
        long int freq_rx = process_channel_to_freq(opts, state, channelr);

        UNUSED(freq_rx);

        cc_scc_freq_stash(state, state->p25_cc_freq);
        // cc_scc_freq_stash(state, freq_rx); //FNE RX
      }

      else if (lc_format == 0x6A)
      {
        fprintf (stderr, " Conventional Fallback");
      }

      else if (lc_format == 0x6B)
      {
        fprintf (stderr, " Message Update - Source ID Extension Required");
      }

      //tune back to CC here - save about 1-2 seconds
      else if (lc_format == 0x4F) //# Call Termination/Cancellation
      {
        uint32_t tgt = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24); //can be individual, or all units (0xFFFFFF)
        fprintf (stderr, " Call Termination; TGT: %d;", tgt);
        memset (state->dmr_pdu_sf[0], 0, sizeof (state->dmr_pdu_sf[0])); //reset storage for any talker alias (or other items)
        //fixes stale GPS persisting across some calls when noSync never occurs
        memset(state->dmr_embedded_gps, 0, sizeof(state->dmr_embedded_gps));
        if (opts->p25_trunk == 1 && state->p25_cc_freq != 0 && opts->p25_is_tuned == 1)
        {

          //clear stale keys if loaded
          if (state->keyloader == 1)
          {
            state->R = 0;
            state->A1[0] = 0;
            state->A2[0] = 0;
            state->A3[0] = 0;
            state->A4[0] = 0;
            state->aes_key_loaded[0] = 0;
            // state->H = 0; //shim for above (this apply here?)
          }

          //Will we need to check for a symbolrate change here, can a P25p2 TDMA-CC system
          //revert back to a phase 1 traffic channel or carry a phase 1 traffic channel?
          if (state->p25_cc_is_tdma == 1)
          {
            state->samplesPerSymbol = 8;
            state->symbolCenter = 3;
            opts->frame_p25p1 = 0; //turn it back off
          }

          //clear heuristics from current traffic channel
          if (opts->frame_p25p1 == 1 && opts->use_heuristics == 1)
          {
            initialize_p25_heuristics(&state->p25_heuristics);
            initialize_p25_heuristics(&state->inv_p25_heuristics);
          }

          //re-enable both slots (failsafe)
          opts->slot1_on = 1;
          opts->slot2_on = 1;

          //rigctl
          if (opts->use_rigctl == 1)
          {
            state->lasttg = 0;
            state->lastsrc = 0;
            state->gi[0] = -1;
            state->payload_algid = 0;
            state->payload_keyid = 0;
            // state->payload_miP = 0;
            //reset some strings
            sprintf (state->call_string[0], "%s", "                     "); //21 spaces
            sprintf (state->call_string[1], "%s", "                     "); //21 spaces
            sprintf (state->active_channel[0], "%s", "");
            sprintf (state->active_channel[1], "%s", "");
            opts->p25_is_tuned = 0;
            state->p25_vc_freq[0] = state->p25_vc_freq[1] = 0;
            if (opts->setmod_bw != 0 ) SetModulation(opts->rigctl_sockfd, opts->setmod_bw);
            SetFreq(opts->rigctl_sockfd, state->p25_cc_freq);
          }
          //rtl
          else if (opts->audio_in_type == 3)
          {
            #ifdef USE_RTLSDR
            state->lasttg = 0;
            state->lastsrc = 0;
            state->gi[0] = -1;
            state->payload_algid = 0;
            state->payload_keyid = 0;
            // state->payload_miP = 0;
            //reset some strings
            sprintf (state->call_string[0], "%s", "                     "); //21 spaces
            sprintf (state->call_string[1], "%s", "                     "); //21 spaces
            sprintf (state->active_channel[0], "%s", "");
            sprintf (state->active_channel[1], "%s", "");
            opts->p25_is_tuned = 0;
            state->p25_vc_freq[0] = state->p25_vc_freq[1] = 0;
            rtl_dev_tune (opts, state->p25_cc_freq);
            #endif
          }
        }
      }

      else fprintf (stderr, " Unknown Format %02X MFID %02X SVC %02X", lc_format, lc_mfid, lc_svcopt);
    }

    //TODO: Look through all LCW format messages and move here if they don't use the MFID field
    //just going to add/fix a few values I've observed for now, one issue with doing so may
    //be where there is a reserved field that is also used as an MFID, i.e., Call Termination 0xF vs Moto Talker EOT 0xF with
    //the reserved field showing the 0x90 for moto in it, and Harris 0xA vs Unit to Unit Voice Call 0xA

    //TODO: Add Identification of Special SU Address values
    //0 - No Unit
    //1-0xFFFFFB - Assignable Units
    //0xFFFFFC - FNE 16777212
    //0xFFFFFD - System Default (FNE Calling Functions, Registration, Mobility)
    //0xFFFFFE - Registration Default (registration transactions from SU)
    //0xFFFFFF - All Units

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x42)
      fprintf (stderr, " Conventional Fallback Indication");

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x57)
      fprintf (stderr, " Extended Function Command");

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x58)
    {
      if (state->p25_custom_bandplan == 0)
      {
        //TODO: Find Samples to Validate this LCW (already have VU working)
        //double check bit start and number of bits on these
        uint8_t   iden = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 4);
        uint16_t    bw = (uint32_t)ConvertBitIntoBytes(&LCW_bits[12], 9);
        uint16_t   off = (uint32_t)ConvertBitIntoBytes(&LCW_bits[21], 9);
        uint16_t space = (uint32_t)ConvertBitIntoBytes(&LCW_bits[30], 10);
        uint32_t  base = (uint32_t)ConvertBitIntoBytes(&LCW_bits[40], 32);

        state->p25_trans_off[iden] = off;
        state->p25_chan_spac[iden] = space;
        state->p25_base_freq[iden] = base;

        int sign = 1;
        if (off & 10)
          sign = 1;
        else sign = -1;
        off &= 0xFF;

        //TODO: Test this
        int spacing = state->p25_chan_spac[iden] * 125;
        int offset = off * spacing * sign; //This one, or
        // int offset = off * sign * 250000; //This one?
        state->p25_trans_off[iden] = offset;

        fprintf (stderr, " Identifier Update LCCIU; Iden: %d; Base Frequency: %d Hz; Bandwidth: %d Hz; Spacing: %d Hz; TX Offset: %+d Hz; FDMA", iden, base*5, bw*125, spacing, offset);

        state->p25_chan_type[iden] = 1; //set as old values for now
        state->p25_chan_tdma[iden] = 0; //set as old values for now
      }
      else fprintf (stderr, " Identifier Update LCCIU; (Custom Bandplan Bypass)");
    }

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x59)
    {
      if (state->p25_custom_bandplan == 0)
      {
        uint8_t   iden = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 4);
        uint8_t  bw_vu = (uint32_t)ConvertBitIntoBytes(&LCW_bits[12], 4);
        uint16_t   off = (uint32_t)ConvertBitIntoBytes(&LCW_bits[16], 14);
        uint16_t space = (uint32_t)ConvertBitIntoBytes(&LCW_bits[30], 10);
        uint32_t  base = (uint32_t)ConvertBitIntoBytes(&LCW_bits[40], 32);

        state->p25_trans_off[iden] = off;
        state->p25_chan_spac[iden] = space;
        state->p25_base_freq[iden] = base;

        int sign = 1;
        if (off >> 13)
          sign = 1;
        else sign = -1;
        off &= 0x1FFF;

        int spacing = state->p25_chan_spac[iden] * 125;
        int offset = off * spacing * sign;
        state->p25_trans_off[iden] = offset;

        int bw = 0;
        if (bw_vu == 4)
          bw = 6250;
        else if (bw_vu == 5)
          bw = 12500;
        else bw = 0; //unknown reserved value

        fprintf (stderr, " Identifier Update VU; Iden: %d; Base Frequency: %d Hz; Bandwidth: %d Hz; Spacing: %d Hz; TX Offset: %+d Hz; FDMA", iden, base*5, bw, spacing, offset);

        state->p25_chan_type[iden] = 1; //set as old values for now
        state->p25_chan_tdma[iden] = 0; //set as old values for now
      }
      else fprintf (stderr, " Identifier Update VU; (Custom Bandplan Bypass)");
    }

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x61)
    {
      fprintf (stderr, " Secondary Control Channel Broadcast \n");
      uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
      uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[16], 8);
      uint16_t channel1 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[24], 16);
      uint8_t sysclass1 = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
      uint16_t channel2 = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
      uint8_t sysclass2 = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
      long int freq1 = 0;
      long int freq2 = 0;

      fprintf (stderr, "  RFSS [%03d] SITE ID [%03d] CHAN1 [%04X] SSC [%02X] CHAN2 [%04X] SSC [%02X]", rfssid, siteid, channel1, sysclass1, channel2, sysclass2);

      freq1 = process_channel_to_freq (opts, state, channel1);
      if (channel1 != channel2)
        freq2 = process_channel_to_freq (opts, state, channel2);

      cc_scc_freq_stash(state, freq1);
      cc_scc_freq_stash(state, freq2);

      state->p2_siteid = siteid;
      state->p2_rfssid = rfssid;
    }

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x62)
    {
      fprintf (stderr, " Adjacent Site Status Broadcast");
      uint8_t lra = (uint8_t)ConvertBitIntoBytes(&LCW_bits[8], 8);
      uint8_t cfva = (uint8_t)ConvertBitIntoBytes(&LCW_bits[16], 4);
      uint8_t sysid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[20], 12);
      uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
      uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
      uint16_t channel = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
      uint8_t ssc = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
      
      fprintf (stderr, " - LRA %02X SYS %03X RFSS %d Site %d CH %04X SSC %X", lra, sysid, rfssid, siteid, channel, ssc);

      //debug print only
      // fprintf (stderr, "\n  ");
      // if (cfva & 0x8) fprintf (stderr, " Conventional");
      // if (cfva & 0x4) fprintf (stderr, " Failure Condition");
      // if (cfva & 0x2) fprintf (stderr, " Up to Date (Correct)");
      // else fprintf (stderr, " Last Known");
      if (cfva & 0x1) fprintf (stderr, " - Connection Active");
      process_channel_to_freq (opts, state, channel);
      //end debug, way too much for a simple link control line

    }

    //This lc_format doesn't use the MFID field
    else if (lc_format == 0x63)
    {
      fprintf (stderr, " RFSS Status Broadcast");
      //same fields as the TSBK, one octet lower (LRA in octet 1)
      uint16_t sysid = (uint16_t)ConvertBitIntoBytes(&LCW_bits[20], 12);
      uint8_t rfssid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[32], 8);
      uint8_t siteid = (uint8_t)ConvertBitIntoBytes(&LCW_bits[40], 8);
      uint16_t channel = (uint16_t)ConvertBitIntoBytes(&LCW_bits[48], 16);
      uint8_t ssc = (uint8_t)ConvertBitIntoBytes(&LCW_bits[64], 8);
      fprintf (stderr, " - SYS %03X RFSS %d Site %d CH %04X SSC %02X", sysid, rfssid, siteid, channel, ssc);
      long int freq = process_channel_to_freq (opts, state, channel);
      cc_scc_freq_stash(state, freq);
    }

    //MFID 90 Embedded GPS
    else if (lc_mfid == 0x90 && lc_opcode == 0x6)
    {
      fprintf (stderr, " MFID90 (Moto)");
      apx_embedded_gps (opts, state, LCW_bits);
    }

    else if (lc_mfid == 0x90 && lc_opcode == 0x0)
    {
      //needed to fill this in, since tuning this on P1 will just leave the TG/SRC as zeroes
      fprintf (stderr, " MFID90 (Moto) Group Regroup Channel User (LCGRGR)");
      uint32_t sg = (uint32_t)ConvertBitIntoBytes(&LCW_bits[32], 16);
      uint32_t src = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
      fprintf (stderr, " SG: %d; SRC: %d;", sg, src);
      if (LCW_bits[16] == 1) fprintf (stderr, " Res;"); //res bit (octet 2)
      if (LCW_bits[17] == 1) fprintf (stderr, " ENC;"); //P-bit (octet 2)
      if (LCW_bits[31] == 1) fprintf (stderr, " EXT;"); //Full SUID next LC (external) (octet 3)
      state->lasttg = sg;
      state->lastsrc = src;
      state->gi[0] = 0;
    }

    else if (lc_mfid == 0x90 && lc_opcode == 0x1)
    {
      fprintf (stderr, " MFID90 (Moto) Group Regroup Channel Update (LCGRGU)");
      uint32_t sg = (uint32_t)ConvertBitIntoBytes(&LCW_bits[24], 16);
      uint32_t ch = (uint32_t)ConvertBitIntoBytes(&LCW_bits[56], 16);
      fprintf (stderr, " SG: %d; CH: %04X;", sg, ch);
      if (LCW_bits[16] == 1) fprintf (stderr, " Res;"); //res bit (octet 2)
      if (LCW_bits[17] == 1) fprintf (stderr, " ENC;"); //P-bit (octet 2)
      state->gi[0] = 0;
    }

    else if (lc_mfid == 0x90 && lc_opcode == 0x3)
      fprintf (stderr, " MFID90 (Moto) Group Regroup Add");

    else if (lc_mfid == 0x90 && lc_opcode == 0x4)
      fprintf (stderr, " MFID90 (Moto) Group Regroup Delete");

    else if (lc_mfid == 0x90 && lc_opcode == 0xF)
    {
      uint32_t src = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
      fprintf (stderr, " MFID90 (Moto) Talker EOT; SRC: %d;", src);
    }

    //look for these in logs
    else if (lc_mfid == 0x90 && lc_opcode == 0x15)
    {
      fprintf (stderr, " MFID90 (Moto) Talker Alias Header");
      apx_embedded_alias_header_phase1 (opts, state, 0, LCW_bits);
    }

    else if (lc_mfid == 0x90 && lc_opcode == 0x17)
    {
      fprintf (stderr, " MFID90 (Moto) Talker Alias Blocks");
      apx_embedded_alias_blocks_phase1 (opts, state, 0, LCW_bits);
    }

    else if (lc_mfid == 0xA4 && lc_opcode > 0x31 && lc_opcode < 0x36)
    {
      fprintf (stderr, " MFIDA4 (Harris) Talker Alias Blocks");
      l3h_embedded_alias_blocks_phase1 (opts, state, 0, LCW_bits);
    }

    //Harris GPS on Phase 1 tested and working
    else if (lc_mfid == 0xA4 && lc_opcode == 0x2A)
    {
      fprintf (stderr, " MFIDA4 (Harris) GPS Block 1");
      memset(state->dmr_pdu_sf[0], 0, sizeof(state->dmr_pdu_sf[0]));
      memcpy(state->dmr_pdu_sf[0], LCW_bits, 16*sizeof(uint8_t)); //opcode and mfid for check
      memcpy(state->dmr_pdu_sf[0]+16, LCW_bits+16, 56*sizeof(uint8_t)); //contents of message in this block
    }

    else if (lc_mfid == 0xA4 && lc_opcode == 0x2B)
    {
      fprintf (stderr, " MFIDA4 (Harris) GPS Block 2");
      memcpy(state->dmr_pdu_sf[0]+16+56, LCW_bits+16, 56*sizeof(uint8_t)); //+16 +56 to offset first block
      uint16_t check = (uint16_t)ConvertBitIntoBytes(&state->dmr_pdu_sf[0][0], 16);
      if (check == 0x2AA4)
        harris_lptt(opts, state, state->dmr_pdu_sf[0]+16, (uint32_t)state->lastsrc, 0, 1);
      else fprintf (stderr, " Missing GPS Block 1");
      memset(state->dmr_pdu_sf[0], 0, sizeof(state->dmr_pdu_sf[0]));
    }

    //observed format value on Harris SNDCP data channel (Phase 2 CC to Phase 1 MPDU channel)
    else if (lc_mfid == 0xA4 && lc_format == 0x0A)
    {
      //Could also just be a Unit to Unit Voice Channel User using the reserved field as the MFID?
      //if it were similar to Unit to Unit though, the TGT and SRC values seem to be reversed
      //this appears to be a data channel indicator, has a matching target and the FNE address in it
      uint32_t src = (uint32_t)ConvertBitIntoBytes(&LCW_bits[24], 24);
      uint32_t tgt = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
      fprintf (stderr, " MFIDA4 (Harris) Data Channel; SRC: %d; TGT: %d;", src, tgt);
    }

    //observed on Tait conventional / uplink (TODO: Move all this to dsd_alias.c)
    else if (lc_mfid == 0xD8 && lc_format == 0x00)
    {
      fprintf (stderr, " MFIDD8 (Tait) Talker Alias: ");
      tait_iso7_embedded_alias_decode(opts, state, 0, 8, LCW_bits);
    }

    //observed alongside Tait Talker Alias ID: 10T
    else if (lc_mfid == 0xD8 && lc_format == 0x01)
    {
      uint32_t wacn = (uint32_t)ConvertBitIntoBytes(&LCW_bits[16], 20);
      uint32_t sys = (uint32_t)ConvertBitIntoBytes(&LCW_bits[36], 12);
      uint32_t rid = (uint32_t)ConvertBitIntoBytes(&LCW_bits[48], 24);
      fprintf (stderr, " MFIDD8 (Tait) Subscriber FQ-SUID: %05X.%03X.%d", wacn, sys, rid);
    }

    //not a duplicate, this one will print if not MFID 0 or 1
    else
    {
      fprintf (stderr, " Unknown Format %02X MFID %02X ", lc_format, lc_mfid);
      if (lc_mfid == 0x90) fprintf (stderr, "(Moto)");
      else if (lc_mfid == 0xA4) fprintf (stderr, "(Harris)");
      else if (lc_mfid == 0xD8) fprintf (stderr, "(Tait)");
    }
  }

  //ending line break
  fprintf (stderr, "\n");

}


