#include "dsd.h"
#include "provoice_const.h"

// #define PVDEBUG

void processProVoice (dsd_opts * opts, dsd_state * state)
{
  int i, j, dibit;
  uint16_t k = 0;
  char imbe7100_fr1[7][24];
  char imbe7100_fr2[7][24];
  char imbe7100_frames[4][7][24];
  memset(imbe7100_fr1, 0, sizeof(imbe7100_fr1));
  memset(imbe7100_fr2, 0, sizeof(imbe7100_fr2));
  memset(imbe7100_frames, 0, sizeof(imbe7100_frames));
  const int *w, *x;

  //raw bits storage for analysis
  uint8_t raw_bits[800];
  memset (raw_bits, 0, sizeof(raw_bits));

  //raw bytes storage for analysis
  uint8_t raw_bytes[100];
  memset (raw_bytes, 0, sizeof(raw_bytes));

  //new stuff, mostly through reverse-engineering / trial and error / guesswork
  unsigned long long int initial = 0;   //initial 64-bits before the lid
  unsigned long long int secondary = 0; //secondary 64-bits after lid, before voice
  unsigned long long int pv_mi = 0;     //mi value found in provoice
  unsigned long long int mi_mask = 0x6969696969696969; //64-bit mask for MI
  uint16_t lid = 0;       //16-bit link id value on non EA systems
  uint16_t group = 0;     //Group value on EA systems when opcode is AA55
  uint16_t opcode = 0;    //only finding consistent values for this on EA systems
  uint16_t between  = 0;  //the 16-bit value in-between voice that is usually 2175
  uint16_t bit_count = 0; //bit count value when looking at the MI when it is a non-zero 0x69 pattern
  uint16_t threshold = 6; //threshold after mask xor and bit count to determine if this is an encryption MI, or non-zero 0x69 pattern

  //reset encryption for this round
  state->payload_miP = 0;
  state->dmr_encL = 0;

  //print group/target and source values if EA trunked
  if (opts->p25_trunk == 1 && opts->p25_is_tuned == 1 && state->ea_mode == 1)
  {
    fprintf (stderr, "%s", KGRN);
    if (state->lasttg > 100000) {
      // I-Call
      fprintf (stderr, " Site: %lld Target: %d Source: %d LCN: %d ",
                state->edacs_site_id, state->lasttg - 100000, state->lastsrc, state->edacs_tuned_lcn);
    } else {
      // Group call
      fprintf (stderr, " Site: %lld Group: %d Source: %d LCN: %d ",
                state->edacs_site_id, state->lasttg, state->lastsrc, state->edacs_tuned_lcn);
    }
    fprintf (stderr, "%s", KNRM);
  }
  //print afs value if standard/networked trunked
  else if (opts->p25_trunk == 1 && opts->p25_is_tuned == 1 && state->ea_mode == 0)
  {
    fprintf (stderr, "%s", KGRN);
    fprintf (stderr, " Site: %lld AFS: %d-%d LCN: %d ",
              state->edacs_site_id, (state->lastsrc >> 7) & 0xF, state->lastsrc & 0x7F, state->edacs_tuned_lcn);
    fprintf (stderr, "%s", KNRM);
  }

  //load all initial bits before voice into raw_bits array for analysis/handling
  for (i = 0; i < 64+16+64; i++)
    raw_bits[k++] = getDibit (opts, state);

  //this may only work on EDACS-EA/Provoice EA, could be non-existent, or shifted on standard/networked/conventional
  if (state->ea_mode == 1)
  {
    opcode = (uint16_t)ConvertBitIntoBytes(&raw_bits[16], 16); //for lack of a better term
    group = (uint16_t)ConvertBitIntoBytes(&raw_bits[46], 16); //Group Value found here on EA system w/ 0xAA55
  }

  //Note: the initial 144-bits is provisioned differently depending on system type
  initial = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[0], 64);
  lid = (uint16_t)ConvertBitIntoBytes(&raw_bits[64], 16);
  secondary = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[80], 64);
  if (opts->payload == 1 && state->ea_mode != 1)
  {
    fprintf (stderr, "\n  MI: %016llX", initial ^ mi_mask);
    fprintf (stderr, "\n LID: %04X", lid);
    fprintf (stderr, " %016llX", secondary);
  }
  else if (opts->payload == 1 && state->ea_mode == 1 && opcode == 0x3333)
  {
    //these are the values that appear before and after the IV, seperated by static or variable content, before IMBE frames start
    initial = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[0], 32);
    secondary = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[96], 48); //on EA input, secondary >> 24 is the Radio ID value, else unknown alternating value
    fprintf (stderr, "\n Link Info: ??: %04llX; OP: %04llX; ??: %06llX; ??: %06llX;", initial >> 16, initial & 0xFFFF, secondary >> 24, secondary & 0xFFFFFF);
  }
  else if (opts->payload == 1 && state->ea_mode == 1 && opcode != 0x3333)
    fprintf (stderr, " OP: %04X;", opcode);

  //out of info above, this is the only relevant info I could figure out, and only when AA55
  if (state->ea_mode == 1 && opcode == 0xAA55 && group != 0xFFFF && group != 0)
    fprintf (stderr, " Group: %04d;", group);

  //for conventional or standard/networked EDACS pV (or unset/unsure)
  if (state->ea_mode == 0 || state->ea_mode == -1)
    pv_mi = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[0], 64);
  else //EDACS extended addressing
    pv_mi = (unsigned long long int)ConvertBitIntoBytes(&raw_bits[32], 64);

  //check received MI vs MASK to see if this is encrypted or not
  for (uint64_t z = 0; z < 64; z++)
    bit_count += (uint16_t) (((pv_mi ^ mi_mask) >> (63ULL-z)) &1);

  //test opcode and bit_count on repeating 0x69, set alg value as appropriate
  if (opcode == 0x3333 || opcode == 0x0000)
  {
    if (bit_count < threshold) //below threshold for this being an encryption MI or non-zero fill
      state->payload_algid = 0x69; //69 for clear (due to 0x69 repeating MI)
    else if (pv_mi == 0) //have observed during "hang-time" non voice, that this can be zero fill
      state->payload_algid = 0x69;
    else if (pv_mi == 0xFFFFFFFFFFFFFFFF) //have observed during "hang-time" non voice, that this can be FFFF fill
      state->payload_algid = 0x69;
    else state->payload_algid = 0xDE; //DE for DES
  }
  else state->payload_algid = 0x69;

  if (state->payload_algid == 0xDE)
    fprintf (stderr, " Encrypted");
  if (opcode == 0x3333 || opcode == 0x0000)
    fprintf (stderr, " Voice");
  else fprintf (stderr, " Data");

  //clear keystream
  memset (state->ks_octetL, 0, sizeof(state->ks_octetL));
  memset (state->static_ks_bits[0], 0, sizeof(state->static_ks_bits[0]));

  //encryption handler
  if (state->payload_algid == 0xDE)
  {
    //mute enc audio on pV
    state->dmr_encL = 1;

    //set MI value
    state->payload_miP = pv_mi;

    //load key, if available
    if (state->keyloader == 1)
    {
      if (state->rkey_array[state->lasttg] != 0) 
        state->R = state->rkey_array[state->lasttg];
      else if (state->rkey_array[0] != 0)
        state->R = state->rkey_array[0];
    }

    //create DES keystream if key loaded
    if (state->R != 0)
    {
      //need 368 bits of keystream total, minimum of 6 output blocks from DES cipher
      des_multi_keystream_output (state->payload_miP, state->R, state->ks_octetL, 1, 6);
      unpack_byte_array_into_bit_array(state->ks_octetL, state->static_ks_bits[0], 6*8);

      //turn mute back off if we have a loaded key
      state->dmr_encL = 0; //mute enc audio on pV
    }

    //print alg/mi/key
    if (opts->payload == 1)
    {
      fprintf (stderr, "\n Alg ID: %02X; IV: %016llX;", state->payload_algid, state->payload_miP);
      if (state->R != 0)
        fprintf (stderr, " KEY: %016llX;", state->R);
    }
  }

  // imbe frames 1,2 first half
  w = pW;
  x = pX;

  for (i = 0; i < 11; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }

    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }

  }

  for (j = 0; j < 6; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  w -= 6;
  x -= 6;
  for (j = 0; j < 4; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  // spacer bits
  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  // imbe frames 1,2 second half
  for (j = 0; j < 2; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  for (i = 0; i < 3; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
  }

  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  w -= 5;
  x -= 5;
  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  for (i = 0; i < 7; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }

    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }

  }

  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }
  w -= 5;
  x -= 5;

  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  //memcpy the two current imbe frames to big frame array
  memcpy(imbe7100_frames[0], imbe7100_fr1, sizeof(imbe7100_fr1));
  memcpy(imbe7100_frames[1], imbe7100_fr2, sizeof(imbe7100_fr2));

  //clear stale frame and reload with next
  memset(imbe7100_fr1, 0, sizeof(imbe7100_fr1));
  memset(imbe7100_fr2, 0, sizeof(imbe7100_fr2));

  // spacer bits
  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  for (i = 0; i < 16; i++)
    raw_bits[k++] = getDibit (opts, state);

  between = (uint16_t)ConvertBitIntoBytes(&raw_bits[k-16], 16);

  // imbe frames 3,4 first half
  w = pW;
  x = pX;
  for (i = 0; i < 11; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }

    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
  }

  for (j = 0; j < 6; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  w -= 6;
  x -= 6;
  for (j = 0; j < 4; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  // spacer bits
  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  // imbe frames 3,4 second half
  for (j = 0; j < 2; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }
  for (i = 0; i < 3; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
  }

  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }
  w -= 5;
  x -= 5;
  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  for (i = 0; i < 7; i++)
  {
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr1[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
    w -= 6;
    x -= 6;
    for (j = 0; j < 6; j++)
    {
      dibit = getDibit (opts, state);
      imbe7100_fr2[*w][*x] = dibit;
      w++;
      x++;
      raw_bits[k++] = dibit;
    }
  }

  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr1[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  w -= 5;
  x -= 5;
  for (j = 0; j < 5; j++)
  {
    dibit = getDibit (opts, state);
    imbe7100_fr2[*w][*x] = dibit;
    w++;
    x++;
    raw_bits[k++] = dibit;
  }

  //memcpy the two current imbe frames to big frame array
  memcpy(imbe7100_frames[2], imbe7100_fr1, sizeof(imbe7100_fr1));
  memcpy(imbe7100_frames[3], imbe7100_fr2, sizeof(imbe7100_fr2));

  //check vs mode or opcode to see if these are voice frames first
  if ( (pv_mi != 0xFFFFFFFFFFFFFFFF && pv_mi != 0) && //test with pv_mi non-zero (observed) and non-F (observed)
     ( (state->ea_mode == 1 && opcode == 0x3333) || state->ea_mode < 1) ) 
  {

    //IMBE 4 frame voice loop
    for (int j = 0; j < 4; j++)
    {
      char imbe_d[88];
      memset(imbe_d, 0, sizeof(imbe_d));

      //process frame information
      state->errs = mbe_eccImbe7100x4400C0 (imbe7100_frames[j]);
      state->errs2 = state->errs;
      mbe_demodulateImbe7100x4400Data (imbe7100_frames[j]);
      state->errs2 += mbe_eccImbe7100x4400Data (imbe7100_frames[j], imbe_d);

      //NOTE: DES KS application is applied to imbe_d such that first 7 bits
      //of imbe_d are not encrypted, and the 7 bits of KS that correspond to
      //those first 7 bits of imbe_d are discarded

      //keystream index counter setup (7, 95, 199, 287)
      state->static_ks_counter[0] = (88*j) + 7;
      if (j > 1) 
        state->static_ks_counter[0] += 16;

      //check the framesum, if it is zero fill, then this frame is not encrypted
      int fsum = 0;
      for (i = 8; i < 88; i++)
        fsum += imbe_d[i];
      
      //apply ks if encrypted frame
      if (fsum != 0)
      {
        for (i = 7; i < 88; i++)
          imbe_d[i] ^= (char)state->static_ks_bits[0][state->static_ks_counter[0]++];
      }

      //print IMBE data and in-between spacer bytes (before conversion)
      if (opts->payload == 1)
      {
        PrintIMBEData (opts, state, imbe_d);
        fprintf (stderr, "7100");

        if (state->errs2 >= 5) //flag any potential non-IMBE frames
          fprintf (stderr, " ***");

        if (j == 1)
          fprintf (stderr, "\n SP: %04X ", between);
      }

      //convert IMBE data to 7200 (p25p1) and finish audio processing
      mbe_convertImbe7100to7200(imbe_d);
      mbe_processImbe4400Dataf (state->audio_out_temp_buf, &state->errs, &state->errs2, state->err_str,
                                imbe_d, state->cur_mp, state->prev_mp, state->prev_mp_enhanced, opts->uvquality);

      //playback audio, wav file save, mbe save, etc if not encrypted at this point and not full or errors (non-IMBE frames)
      if (state->dmr_encL == 0 && state->errs2 < 5)
      {
        if (opts->floating_point == 0)
        {
          processAudio(opts, state);
          playSynthesizedVoiceMS(opts, state);
        }
          
        if (opts->floating_point == 1)
        {
          memcpy (state->f_l, state->audio_out_temp_buf, sizeof(state->f_l));
          playSynthesizedVoiceFM(opts, state);
        }

        //wav file
        if (opts->wav_out_f != NULL)
          writeSynthesizedVoice (opts, state);

        //mbe file
        if (opts->mbe_out_f != NULL)
          saveImbe4400Data (opts, state, imbe_d);

      } //end encryption / KS check

    } //end IMBE 4V loop

  } //end voice frame / opcode check

  // spacer bits
  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

  dibit = getDibit (opts, state);
  raw_bits[k++] = dibit;

#ifdef PVDEBUG

  //payload on all raw bytes for analysis
  if (opts->payload == 1)
  {

    fprintf (stderr, "\n pV Payload Dump: \n  ");
    for (i = 0; i < k/8; i++)
    {

      uint16_t top = (uint16_t)ConvertBitIntoBytes(raw_bits+(i*8), 16);

      //0EBF seems to be the common delimitor between sets of info (duplicate or not)
      if (top == 0x0EBF && i != 0)
        fprintf (stderr, "\n  ");

      raw_bytes[i] = (uint8_t)ConvertBitIntoBytes(raw_bits+(i*8), 8);
      fprintf (stderr, "%02X", raw_bytes[i]);

    }
  }

#endif

  //line break at end of frame
  fprintf (stderr,"\n");

}
