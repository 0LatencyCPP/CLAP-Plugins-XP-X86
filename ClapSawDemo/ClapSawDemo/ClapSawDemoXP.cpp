#include <windows.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(_MSC_VER) && (_MSC_VER < 1800) && !defined(__cplusplus)
typedef unsigned char bool;
#define true 1
#define false 0
#endif
#include <clap/clap.h>

static const float pival = 3.14159265358979323846f;
static const int MAX_VOICES = 32;
static const int MAX_UNI = 7;

static inline double clampD(double v, double lo, double hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}
static inline float clampF(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// ============================================================================
// Exact SawDemoVoice DSP Engine (Backported to VS 2010 Pro C++03)
// ============================================================================
struct SawDemoVoice {
    int portid, channel, key, note_id;
    int unison;
    float uniSpread, uniSpreadMod;
    float oscDetune, oscDetuneMod;
    int filterMode;
    float cutoff, res, cutoffMod, resMod;
    bool ampGate;
    float ampAttack, ampRelease;
    float preFilterVCA, preFilterVCAMod, volumeNoteExpressionValue;
    float pitchNoteExpressionValue, pitchBendWheel;
    float sampleRate;

    enum AEGMode { OFF = 0, ATTACK, HOLD, NEWLY_OFF, RELEASING } state;
    float L, R;

    struct StereoSimperSVF {
        float ic1eq[2], ic2eq[2];
        float g, k, gk, a1, a2, a3, ak;
        enum Mode { LP = 0, HP, BP, NOTCH, PEAK, ALL } mode;

        StereoSimperSVF() : g(0), k(0), gk(0), a1(0), a2(0), a3(0), ak(0), mode(LP) { init(); }
        void init() { ic1eq[0] = ic1eq[1] = 0.0f; ic2eq[0] = ic2eq[1] = 0.0f; }

        void setCoeff(float key, float res, float srInv) {
            double co = 440.0 * pow(2.0, (key - 69.0) / 12.0);
            co = clampD(co, 10.0, 15000.0);
            res = clampF(res, 0.01f, 0.99f);
            g = (float)tan((double)pival * co * srInv);
            k = 2.0f - 2.0f * res;
            gk = g + k;
            a1 = 1.0f / (1.0f + g * gk);
            a2 = g * a1;
            a3 = g * a2;
            ak = gk * a1;
        }

        void step(float &L, float &R) {
            float vin[2] = { L, R };
            float resOut[2] = { 0.0f, 0.0f };
            for (int c = 0; c < 2; ++c) {
                float v3 = vin[c] - ic2eq[c];
                float v0 = a1 * v3 - ak * ic1eq[c];
                float v1 = a2 * v3 + a1 * ic1eq[c];
                float v2 = a3 * v3 + a2 * ic1eq[c] + ic2eq[c];
                ic1eq[c] = 2.0f * v1 - ic1eq[c];
                ic2eq[c] = 2.0f * v2 - ic2eq[c];
                switch (mode) {
                    case LP:    resOut[c] = v2; break;
                    case BP:    resOut[c] = v1; break;
                    case HP:    resOut[c] = v0; break;
                    case NOTCH: resOut[c] = v2 + v0; break;
                    case PEAK:  resOut[c] = v2 - v0; break;
                    case ALL:   resOut[c] = v2 + v0 - k * v1; break;
                }
            }
            L = resOut[0];
            R = resOut[1];
        }
    } filter;

    double baseFreq, srInv;
    float time, releaseFrom;
    float panL[MAX_UNI], panR[MAX_UNI], unitShift[MAX_UNI], norm[MAX_UNI];
    double phase[MAX_UNI], dPhase[MAX_UNI], dPhaseInv[MAX_UNI];

    SawDemoVoice()
        : portid(0), channel(0), key(60), note_id(-1), unison(3),
          uniSpread(10.0f), uniSpreadMod(0.0f), oscDetune(0.0f), oscDetuneMod(0.0f),
          filterMode(0), cutoff(69.0f), res(0.7f), cutoffMod(0.0f), resMod(0.0f),
          ampGate(false), ampAttack(0.01f), ampRelease(0.2f),
          preFilterVCA(1.0f), preFilterVCAMod(0.0f), volumeNoteExpressionValue(0.0f),
          pitchNoteExpressionValue(0.0f), pitchBendWheel(0.0f), sampleRate(44100.0f),
          state(OFF), L(0.0f), R(0.0f), baseFreq(440.0), srInv(1.0 / 44100.0),
          time(0.0f), releaseFrom(1.0f) {}


    bool isPlaying() const { return state != OFF && state != NEWLY_OFF; }

    void recalcPitch() {
        baseFreq = 440.0 * pow(2.0, ((key + pitchNoteExpressionValue + pitchBendWheel +
                                      (oscDetune + oscDetuneMod) / 100.0) - 69.0) / 12.0);
        for (int i = 0; i < unison; ++i) {
            dPhase[i] = (baseFreq * pow(2.0, (uniSpread + uniSpreadMod) * unitShift[i] / 100.0 / 12.0)) / sampleRate;
            dPhaseInv[i] = 1.0 / dPhase[i];
        }
    }

    void recalcFilter() {
        StereoSimperSVF::Mode newfm = (StereoSimperSVF::Mode)filterMode;
        if (newfm != filter.mode) filter.init();
        filter.mode = newfm;
        filter.setCoeff(cutoff + cutoffMod, res + resMod, (float)srInv);
    }

    void start(int k) {
        srInv = 1.0 / sampleRate;
        filter.init();
        key = k;
        state = (ampAttack > 0.0f ? ATTACK : HOLD);
        time = 0.0f;
        if (unison == 1) {
            unitShift[0] = 0.0f; panL[0] = 1.0f; panR[0] = 1.0f; phase[0] = 0.0; norm[0] = 1.0f;
        } else {
            for (int i = 0; i < unison; ++i) {
                float dI = 1.0f * i / (unison - 1);
                unitShift[i] = 2.0f * dI - 1.0f;
                phase[i] = dI;
                panL[i] = (float)cos(0.5 * pival * dI);
                panR[i] = (float)sin(0.5 * pival * dI);
                norm[i] = 1.0f / sqrt((float)unison);
            }
        }
        recalcPitch();
        recalcFilter();
    }

    void release() {
        state = RELEASING;
        time = 0.0f;
        if (time >= ampRelease) state = NEWLY_OFF;
    }

    void step() {
        float AR = 1.0f;
        if (state == ATTACK) {
            AR = time / ampAttack;
            releaseFrom = AR;
            time += (float)srInv;
            if (time >= ampAttack) state = HOLD;
            if (ampGate) AR = 1.0f;
        } else if (state == RELEASING) {
            float tn = time / ampRelease;
            float tf = 1.0f - tn;
            AR = releaseFrom * tf;
            time += (float)srInv;
            if (time >= ampRelease) state = NEWLY_OFF;
            if (ampGate) {
                AR = 1.0f;
                const float lastSeg = 0.02f;
                if (tn > (1.0f - lastSeg)) AR = 1.0f - (tn - (1.0f - lastSeg)) / lastSeg;
            }
        } else if (state == HOLD) {
            AR = 1.0f; time = 0.0f; releaseFrom = 1.0f;
        }

        AR *= (preFilterVCA + preFilterVCAMod + volumeNoteExpressionValue);
        L = 0.0f; R = 0.0f;

        for (int i = 0; i < unison; ++i) {
            double phaseSteps[3];
            for (int q = -2; q <= 0; ++q) {
                double ph = phase[i] + q * dPhase[i];
                ph = ph - floor(ph);
                ph = ph * 2.0 - 1.0;
                phaseSteps[q + 2] = (ph * ph - 1.0) * ph / 6.0;
            }
            double saw = (phaseSteps[0] + phaseSteps[2] - 2.0 * phaseSteps[1]) * 0.25 * dPhaseInv[i] * dPhaseInv[i];
            L += (float)(0.2 * norm[i] * AR * panL[i] * saw);
            R += (float)(0.2 * norm[i] * AR * panR[i] * saw);
            phase[i] += dPhase[i];
            if (phase[i] > 1.0) phase[i] -= 1.0;
        }
        filter.step(L, R);
    }
};

// ============================================================================
// CLAP Plugin Interface (All 10 ClapSawDemo Parameters)
// ============================================================================
struct ClapSawDemoXP {
    clap_plugin_t plugin;
    const clap_host_t* host;
    double sampleRate;
    double params[10];
    SawDemoVoice voices[MAX_VOICES];
};

static float scaleTimeParamToSeconds(float param) {
    double scaleTime = clampD((param - 2.0 / 3.0) * 6.0, -100.0, 2.0);
    return powf(2.0f, (float)scaleTime);
}

static const char* sFeatures[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, NULL };
static const clap_plugin_descriptor_t sDesc = {
    CLAP_VERSION,
    "org.surge-synth-team.clap-saw-demo",
    "Clap Saw Demo Synth",
    "Surge Synth Team",
    "https://surge-synth-team.org",
    "", "", "1.0.0",
    "A simple sawtooth synth to show CLAP features.",
    sFeatures
};

static uint32_t CLAP_ABI param_count(const clap_plugin_t* p) { return 10; }

static bool CLAP_ABI param_get_info(const clap_plugin_t* p, uint32_t idx, clap_param_info_t* info) {
    if (idx >= 10) return false;
    memset(info, 0, sizeof(*info));
    info->id = idx;
    info->flags = CLAP_PARAM_IS_AUTOMATABLE;
    switch (idx) {
        case 0: strcpy(info->name, "Unison Count");   info->min_value = 1;    info->max_value = 7;   info->default_value = 3;    break;
        case 1: strcpy(info->name, "Unison Spread");  info->min_value = 0;    info->max_value = 100; info->default_value = 10;   break;
        case 2: strcpy(info->name, "Osc Detune");     info->min_value = -200; info->max_value = 200; info->default_value = 0;    break;
        case 3: strcpy(info->name, "Amp Attack");     info->min_value = 0;    info->max_value = 1;   info->default_value = 0.01; break;
        case 4: strcpy(info->name, "Amp Release");    info->min_value = 0;    info->max_value = 1;   info->default_value = 0.2;  break;
        case 5: strcpy(info->name, "Amp Is Gate");    info->min_value = 0;    info->max_value = 1;   info->default_value = 0;    break;
        case 6: strcpy(info->name, "Pre Filter VCA"); info->min_value = 0;    info->max_value = 1;   info->default_value = 1.0;  break;
        case 7: strcpy(info->name, "Cutoff");         info->min_value = 1;    info->max_value = 127; info->default_value = 69;   break;
        case 8: strcpy(info->name, "Resonance");      info->min_value = 0;    info->max_value = 1;   info->default_value = 0.7;  break;
        case 9: strcpy(info->name, "Filter Type");    info->min_value = 0;    info->max_value = 5;   info->default_value = 0;    break;
    }
    return true;
}

static bool CLAP_ABI param_get_value(const clap_plugin_t* p, clap_id id, double* val) {
    if (id >= 10) return false;
    *val = ((ClapSawDemoXP*)p->plugin_data)->params[id];
    return true;
}

static bool CLAP_ABI param_value_to_text(const clap_plugin_t* p, clap_id id, double val, char* buf, uint32_t sz) {
    _snprintf(buf, sz, "%.2f", val);
    return true;
}

static bool CLAP_ABI param_text_to_value(const clap_plugin_t* p, clap_id id, const char* txt, double* val) {
    *val = atof(txt);
    return true;
}

static void CLAP_ABI param_flush(const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t* out) {}

static const clap_plugin_params_t sParams = {
    param_count, param_get_info, param_get_value, param_value_to_text, param_text_to_value, param_flush
};

static void pushParams(ClapSawDemoXP* s) {
    for (int i = 0; i < MAX_VOICES; ++i) {
        SawDemoVoice& v = s->voices[i];
        if (v.isPlaying()) {
            v.uniSpread = (float)s->params[1];
            v.oscDetune = (float)s->params[2];
            v.ampAttack = scaleTimeParamToSeconds((float)s->params[3]);
            v.ampRelease = scaleTimeParamToSeconds((float)s->params[4]);
            v.ampGate = s->params[5] > 0.5;
            v.preFilterVCA = (float)s->params[6];
            v.cutoff = (float)s->params[7];
            v.res = (float)s->params[8];
            v.filterMode = (int)s->params[9];
            v.recalcPitch();
            v.recalcFilter();
        }
    }
}

static void startVoice(ClapSawDemoXP* s, int port, int ch, int key, int noteid) {
    int slot = -1;
    for (int i = 0; i < MAX_VOICES; ++i) {
        if (s->voices[i].state == SawDemoVoice::OFF || s->voices[i].state == SawDemoVoice::NEWLY_OFF) {
            slot = i; break;
        }
    }
    if (slot < 0) slot = rand() % MAX_VOICES;
    SawDemoVoice& v = s->voices[slot];
    v.sampleRate = (float)s->sampleRate;
    v.unison = (int)clampD(s->params[0], 1.0, 7.0);
    v.uniSpread = (float)s->params[1];
    v.oscDetune = (float)s->params[2];
    v.ampAttack = scaleTimeParamToSeconds((float)s->params[3]);
    v.ampRelease = scaleTimeParamToSeconds((float)s->params[4]);
    v.ampGate = s->params[5] > 0.5;
    v.preFilterVCA = (float)s->params[6];
    v.cutoff = (float)s->params[7];
    v.res = (float)s->params[8];
    v.filterMode = (int)s->params[9];
    v.portid = port; v.channel = ch; v.note_id = noteid;
    v.cutoffMod = v.oscDetuneMod = v.resMod = v.preFilterVCAMod = v.uniSpreadMod = 0.0f;
    v.volumeNoteExpressionValue = v.pitchNoteExpressionValue = 0.0f;
    v.start(key);
}

static bool CLAP_ABI plug_init(const clap_plugin_t* p) { return true; }
static void CLAP_ABI plug_destroy(const clap_plugin_t* p) { delete (ClapSawDemoXP*)p->plugin_data; }
static bool CLAP_ABI plug_activate(const clap_plugin_t* p, double sr, uint32_t minF, uint32_t maxF) {
    ClapSawDemoXP* s = (ClapSawDemoXP*)p->plugin_data;
    s->sampleRate = sr;
    for (int i = 0; i < MAX_VOICES; ++i) s->voices[i].sampleRate = (float)sr;
    return true;
}
static void CLAP_ABI plug_deactivate(const clap_plugin_t* p) {}
static bool CLAP_ABI plug_start_processing(const clap_plugin_t* p) { return true; }
static void CLAP_ABI plug_stop_processing(const clap_plugin_t* p) {}
static void CLAP_ABI plug_reset(const clap_plugin_t* p) {
    ClapSawDemoXP* s = (ClapSawDemoXP*)p->plugin_data;
    for (int i = 0; i < MAX_VOICES; ++i) s->voices[i].state = SawDemoVoice::OFF;
}

static clap_process_status CLAP_ABI plug_process(const clap_plugin_t* p, const clap_process_t* proc) {
    ClapSawDemoXP* s = (ClapSawDemoXP*)p->plugin_data;
    if (proc->audio_outputs_count <= 0) return CLAP_PROCESS_SLEEP;

    float** out = proc->audio_outputs[0].data32;
    uint32_t evCount = proc->in_events ? proc->in_events->size(proc->in_events) : 0;
    uint32_t nextEv = 0;

    for (uint32_t i = 0; i < proc->frames_count; ++i) {
        while (nextEv < evCount) {
            const clap_event_header_t* hdr = proc->in_events->get(proc->in_events, nextEv);
            if (hdr->time > i) break;
            if (hdr->space_id == CLAP_CORE_EVENT_SPACE_ID) {
                if (hdr->type == CLAP_EVENT_NOTE_ON) {
                    const clap_event_note_t* n = (const clap_event_note_t*)hdr;
                    startVoice(s, n->port_index, n->channel, n->key, n->note_id);
                } else if (hdr->type == CLAP_EVENT_NOTE_OFF) {
                    const clap_event_note_t* n = (const clap_event_note_t*)hdr;
                    for (int v = 0; v < MAX_VOICES; ++v) {
                        if (s->voices[v].isPlaying() && s->voices[v].key == n->key) s->voices[v].release();
                    }
                } else if (hdr->type == CLAP_EVENT_MIDI) {
                    const clap_event_midi_t* m = (const clap_event_midi_t*)hdr;
                    uint8_t st = m->data[0] & 0xF0;
                    if (st == 0x90 && m->data[2] > 0) startVoice(s, m->port_index, m->data[0] & 0x0F, m->data[1], -1);
                    else if (st == 0x80 || (st == 0x90 && m->data[2] == 0)) {
                        for (int v = 0; v < MAX_VOICES; ++v) {
                            if (s->voices[v].isPlaying() && s->voices[v].key == m->data[1]) s->voices[v].release();
                        }
                    }
                } else if (hdr->type == CLAP_EVENT_PARAM_VALUE) {
                    const clap_event_param_value_t* pv = (const clap_event_param_value_t*)hdr;
                    if (pv->param_id < 10) {
                        s->params[pv->param_id] = pv->value;
                        pushParams(s);
                    }
                }
            }
            nextEv++;
        }

        out[0][i] = 0.0f;
        out[1][i] = 0.0f;
        for (int v = 0; v < MAX_VOICES; ++v) {
            if (s->voices[v].isPlaying()) {
                s->voices[v].step();
                out[0][i] += s->voices[v].L;
                out[1][i] += s->voices[v].R;
            } else if (s->voices[v].state == SawDemoVoice::NEWLY_OFF) {
                s->voices[v].state = SawDemoVoice::OFF;
            }
        }
    }
    return CLAP_PROCESS_CONTINUE;
}

static const void* CLAP_ABI plug_get_extension(const clap_plugin_t* p, const char* id) {
    if (!strcmp(id, CLAP_EXT_PARAMS)) return &sParams;
    return NULL;
}
static void CLAP_ABI plug_on_main_thread(const clap_plugin_t* p) {}

static uint32_t CLAP_ABI fac_count(const clap_plugin_factory_t* f) { return 1; }
static const clap_plugin_descriptor_t* CLAP_ABI fac_desc(const clap_plugin_factory_t* f, uint32_t i) {
    return i == 0 ? &sDesc : NULL;
}
static const clap_plugin_t* CLAP_ABI fac_create(const clap_plugin_factory_t* f, const clap_host_t* host, const char* id) {
    if (strcmp(id, sDesc.id)) return NULL;
    ClapSawDemoXP* s = new ClapSawDemoXP();
    s->host = host;
    s->sampleRate = 44100.0;
    s->params[0] = 3; s->params[1] = 10; s->params[2] = 0; s->params[3] = 0.01;
    s->params[4] = 0.2; s->params[5] = 0; s->params[6] = 1.0; s->params[7] = 69;
    s->params[8] = 0.7; s->params[9] = 0;
    memset(&s->plugin, 0, sizeof(s->plugin));
    s->plugin.desc = &sDesc;
    s->plugin.plugin_data = s;
    s->plugin.init = plug_init;
    s->plugin.destroy = plug_destroy;
    s->plugin.activate = plug_activate;
    s->plugin.deactivate = plug_deactivate;
    s->plugin.start_processing = plug_start_processing;
    s->plugin.stop_processing = plug_stop_processing;
    s->plugin.reset = plug_reset;
    s->plugin.process = plug_process;
    s->plugin.get_extension = plug_get_extension;
    s->plugin.on_main_thread = plug_on_main_thread;
    return &s->plugin;
}

static const clap_plugin_factory_t sFactory = { fac_count, fac_desc, fac_create };
static bool CLAP_ABI entry_init(const char* path) { return true; }
static void CLAP_ABI entry_deinit(void) {}
static const void* CLAP_ABI entry_get_factory(const char* id) {
    return !strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &sFactory : NULL;
}

extern "C" __declspec(dllexport) const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION, entry_init, entry_deinit, entry_get_factory
};
