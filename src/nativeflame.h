#pragma once
// Native VFX trial: one small, recolored altar effect. No gameplay entities are created.
namespace nativeflame {
using Create = uint32_t*(*)(uint32_t*,void*,const void*,const void*,const void*);
using Destroy = void(*)(void*,uint32_t);
using Move = void(*)(void*,uint32_t,const void*);
using UpdateParameters = void(*)(void*,uint32_t,const void*);
inline UpdateParameters updateParameters=nullptr;
struct LightState { alignas(16) uint8_t parameters[64]{}; uint8_t baseline[64]{}; int probe=-1; float probeValue=1; int offset=-1; float distant=0, factor=1; ULONGLONG nextUpdate=0; };
inline LightState lights[128]{};
inline std::atomic<int> probeOffset{-1};
inline std::atomic<float> probeFactor{1.0f};
inline Create create=nullptr; inline Destroy destroy=nullptr; inline Move move=nullptr;
inline void*(*client)()=nullptr;
inline void* owner=nullptr; inline uint32_t handles[128]{}; inline bool tried=false;
inline const uint8_t reference[16]={0xcb,0xaf,0x74,0xa5,0x93,0x41,0xdc,0x4d,0xa2,0xe4,0xd5,0xf7,0x78,0xf4,0xd9,0x15};
inline const uint8_t cleanReference[16]={0x82,0x72,0xef,0xa2,0x47,0x3f,0x77,0x47,0xa8,0x1e,0x3b,0xf3,0x52,0x2b,0xe6,0xf1};
// The renderer's place in a scene, from the game's scene wrappers ("mov rcx, [rcx + x]; jmp", dozens): 0x98 up to the
// 11-04 build, 0xa0 since the 2026-12-01 patch. 0 = not found.
inline size_t SceneRenderer() {
    static const size_t offset = [] {
        auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        auto sec = IMAGE_FIRST_SECTION(nt);
        unsigned counts[0x10]{};
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (memcmp(sec->Name, ".text", 5) != 0) continue;
            const uint8_t* p = base + sec->VirtualAddress;
            for (size_t k = 1; k + 8 <= sec->Misc.VirtualSize; ++k) {
                if (p[k] != 0x48 || p[k + 1] != 0x8B || p[k + 2] != 0x89 || p[k - 1] != 0xCC || p[k + 7] != 0xE9) continue;
                uint32_t disp; memcpy(&disp, p + k + 3, 4);
                if (disp >= 0x80 && disp < 0x100 && !(disp & 7)) ++counts[(disp - 0x80) / 8];
            }
        }
        unsigned best = 0;
        for (unsigned i = 1; i < 0x10; ++i) if (counts[i] > counts[best]) best = i;
        return counts[best] >= 20 ? size_t(0x80 + best * 8) : size_t(0);
    }();
    return offset;
}
inline void* Manager() {
    if(!client) return nullptr;
    auto c=static_cast<uint8_t*>(client()); if(!c)return nullptr;
    auto scene=*reinterpret_cast<uint8_t**>(c+0x188); if(!scene)return nullptr;
    if(!SceneRenderer())return nullptr; auto renderer=*reinterpret_cast<uint8_t**>(scene+SceneRenderer()); if(!renderer)return nullptr;
    return *reinterpret_cast<void**>(renderer+0x950);
}
inline void ClearSlot(int slot) {
    if(slot<0||slot>=128)return;
    __try { if(handles[slot] && owner && destroy && Manager()==owner) destroy(owner,handles[slot]); }
    __except(EXCEPTION_EXECUTE_HANDLER) { Log("native flame: cleanup failed"); }
    handles[slot]=0;
}
inline void Clear() {
    for(int i=0;i<128;++i)ClearSlot(i);
    owner=nullptr;
}
inline bool Draw(int slot,const float position[3],float cameraDistance) {
    if(slot<0||slot>=128)return false;
    const uint8_t* effectReference=reference;
    auto& handle=handles[slot];
    // Smoothstep: 5% brightness within 3m, full current brightness from 10m outward.
    float t=std::isfinite(cameraDistance)?fmaxf(0.0f,fminf(1.0f,(cameraDistance-3.0f)/7.0f)):1.0f;
    float lightFactor=0.05f+0.95f*t*t*(3.0f-2.0f*t);
    auto& light=lights[slot];
    __try {
        if(!tried) {
            tried=true;
            create=reinterpret_cast<Create>(FindUnique("48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 48 8B 6A 08 48 8B FA 48 8B 52 28 49 8B F1 4D 8B D8 4C 8B F1"));
            destroy=reinterpret_cast<Destroy>(FindUnique("85 D2 0F 84 ?? ?? ?? ?? 48 8B C4 56 57 48 81 EC E8 00 00 00 48 8B 71 08 48 8B F9 0F B7 CA 48 3B 4F 58 0F 83 ?? ?? ?? ?? 48 89 58 08"));
            move=reinterpret_cast<Move>(FindUnique("48 83 EC 28 4D 8B C8 4C 8B D1 85 D2 0F 84 ?? ?? ?? ?? 44 0F B7 C2 4C 3B 41 58 0F 83 ?? ?? ?? ?? 4B 8D 0C 40 4D 8B 42 50 48 C1 E1 06"));
            updateParameters=reinterpret_cast<UpdateParameters>(FindUnique("85 D2 0F 84 ?? ?? ?? ?? 48 89 74 24 20 57 48 83 EC 20 48 8B F9 49 8B F0 0F B7 CA 48 3B 4F 58 0F 83 ?? ?? ?? ?? 48 89 5C 24 30 48 8D 1C 49 48 C1 E3 06 48 03 5F 50"));
            Log("native flame: parameter updater=%p",updateParameters);
            Log("native flame: create=%p destroy=%p move=%p",create,destroy,move);
        }
        if(!create||!destroy||!move||!updateParameters)return false;
        auto manager=static_cast<uint8_t*>(Manager()); if(!manager){Clear();return false;}
        if(owner!=manager){memset(handles,0,sizeof(handles));owner=manager;}
        // Spatial: fixed-point position, quaternion, then three-axis scale.
        struct Spatial { int64_t p[3]; float q[4]; float scale[3]; float pad; } spatial{};
        for(int i=0;i<3;++i)spatial.p[i]=static_cast<int64_t>(position[i]*4294967296.0);
        spatial.q[3]=1; spatial.scale[0]=spatial.scale[1]=spatial.scale[2]=0.22f;
        if(!handle) {
            auto system=*reinterpret_cast<uint8_t**>(manager+8); if(!system)return false;
            auto cap=*reinterpret_cast<uint64_t*>(system+0x1be8);if(!cap||cap>65536)return false;
            auto used=*reinterpret_cast<uint64_t**>(system+0x1be0);
            auto keys=*reinterpret_cast<uint8_t**>(system+0x1c00);
            auto values=*reinterpret_cast<uint32_t**>(system+0x1c18);
            uint8_t* blob=nullptr;
            for(uint64_t i=0;i<cap;++i)if((used[i/64]>>(i%64)&1)&&!memcmp(keys+i*16,effectReference,16)){
                auto records=*reinterpret_cast<uint8_t**>(system+0x1c38);
                blob=*reinterpret_cast<uint8_t**>(records+values[i]*0xc0+0x10);break;
            }
            if(!blob)return false; // Creation asserts for unknown/unloaded references.
            alignas(16) uint8_t parameters[0x48]{}; memcpy(parameters,blob+0x74,64); parameters[0x40]=1;
            // Change only reflected packed-colour parameters; preserve all other defaults.
            auto n=*reinterpret_cast<uint32_t*>(blob+0x70);if(n>64)return false;
            auto fields=blob+0x6c+*reinterpret_cast<int32_t*>(blob+0x6c);
            for(uint32_t i=0;i<n;++i){auto f=fields+i*12;
                if(*reinterpret_cast<uint32_t*>(f+4)==0x53039620 && f[9]==4 && f[8]<=60)
                    *reinterpret_cast<uint32_t*>(parameters+f[8])=0xff807a74u;
            }
            light=LightState{};
            // light_intensity is a verified FNV-1a name (0x0fd9ca11).
            for(uint32_t i=0;i<n;++i){auto f=fields+i*12;
                if(*reinterpret_cast<uint32_t*>(f)==0x0fd9ca11 && f[9]==4 && f[8]<=60) {
                    light.offset=f[8];
                    light.distant=0.125f; // Preserve the accepted far-distance output across effect assets.
                    *reinterpret_cast<float*>(parameters+f[8])=light.distant*lightFactor;
                }
            }
            // Diagnostic: isolate reflected boolean 0x2e2a1deb on this private trial only.
            // Never modify the shared altar resource or other world effects.
            for(uint32_t i=0;i<n;++i){auto f=fields+i*12;
                if(*reinterpret_cast<uint32_t*>(f)==0x2e2a1deb &&
                   *reinterpret_cast<uint32_t*>(f+4)==0xa2746cb5 && f[9]==4 && f[8]<=60)
                    *reinterpret_cast<uint32_t*>(parameters+f[8])=0;
            }
            memcpy(light.parameters,parameters,64);
            memcpy(light.baseline,parameters,64);
            light.factor=lightFactor;
            light.nextUpdate=GetTickCount64()+50;
            create(&handle,manager,effectReference,&spatial,parameters);
            Log("native flame: marker %d created handle=%u",slot,handle);
        } else {
            move(manager,handle,&spatial);
            ULONGLONG now=GetTickCount64();
            if(light.offset>=0 && now>=light.nextUpdate) {
                light.nextUpdate=now+50; // Bound parameter uploads to 20Hz per light.
                int probe=probeOffset.load(); float value=probeFactor.load();
                if(fabsf(lightFactor-light.factor)>0.0005f || probe!=light.probe || value!=light.probeValue) {
                    memcpy(light.parameters,light.baseline,64);
                    if(probe>=0) *reinterpret_cast<float*>(light.parameters+probe) *= value;
                    *reinterpret_cast<float*>(light.parameters+light.offset)=light.distant*lightFactor;
                    light.probe=probe;light.probeValue=value;
                    updateParameters(manager,handle,light.parameters);
                    light.factor=lightFactor;
                }
            }
        }
        return handle!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { Log("native flame: trial fault; disabling"); create=nullptr; Clear(); return false; }
}
}
