#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef void *DNA;
DNA dna_new(void);
void dna_free(DNA);
int dna_import(DNA, const float *, const float *, int frames, int rate,
               int fast);
float dna_progress(DNA);
void dna_cancel(DNA);
int dna_file(DNA, const char *path, int mode, int pad);
double dna_bpm(DNA);
int dna_count(DNA);
int dna_note(DNA, int pad);
const char *dna_name(DNA, int pad);
float dna_param(DNA, int pad, int key);
void dna_set(DNA, int pad, int key, float value);
int dna_variation(DNA, unsigned seed, float amount, float swing);
void dna_wave(DNA, int pad, float *peaks, int bins);
int dna_event(DNA, int index, double *position);
int dna_history(DNA, int redo);
int dna_take(DNA, int pad);
void dna_rename(DNA, int pad, const char *name);
int dna_edit(DNA, int pad, double position, int velocity);
#ifdef __cplusplus
}
#endif
