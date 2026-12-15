// Practice-only port of UFO's Extra last spell, Grudge Bow "The Bow of Genzanmi
// Yorimasa" (stage07boss.ecl BossCard10 and its At1/At2/At3 subs), onto New
// Classic's Extra boss.
//
// A small host script replaces two of NC's sub table entries for the attempt:
// it declares the card, sets life and the time limit, and idles. The pattern
// (ports/genzanmi_bow.h, shared with the original EoSD port) runs once per
// frame after the enemy update, through NC's own laser and bullet spawners.
// Its state lives in the boss's ECL variables, so replays, seeks and
// takeovers see the same game memory as everything else.
#include "module.h"
#include "../ports/genzanmi_bow.h"
#include <algorithm>
#include <cstring>

namespace THPrac::TH06NC {
namespace {
namespace Bow = ::THPrac::Ports::GenzanmiBow;
using namespace ::THPrac::Ports;

// Spell ids from 0x86 on are outside NC's card history: nothing is recorded.
constexpr int SpellId=200;
// Sub ids whose table entries carry the host for the attempt. The Extra boss
// enters 101 as for Fragile Wing; 106 is Creeping Bloodstain's, unused then.
constexpr int MainSlot=101, DeathSlot=106;

// NC enemy fields (New Classic only, unlike Off::): ECL variables I4..I7 and
// F0..F1, the boss timer, and the laser and bullet shooters the ECL fills
// before spawning.
constexpr size_t EnemyI4=0x70, EnemyI5=0x74, EnemyI6=0x78, EnemyI7=0x7c, EnemyF0=0x58, EnemyF1=0x5c;
constexpr size_t EnemyTimer=4;
constexpr size_t LaserShooter=0xc0, BulletShooter=0x26c;
// NC Laser: width, frame timer, tail and head offsets along the angle,
// angle, duration (tagged here), speed, in-use flag, origin, state.
constexpr size_t LaserStride=0x298;
constexpr size_t LaserTimer=0xc, LaserStart=0x10, LaserEnd=0x14, LaserAngle=0x260,
    LaserDuration=0x268, LaserSpeed=0x26c, LaserInUse=0x274, LaserX=0x278, LaserY=0x27c, LaserState=0x290;

template<class T> T& at(char* p,size_t offset) { return *reinterpret_cast<T*>(p+offset); }
template<class T> T& game(uintptr_t rva) { return *reinterpret_cast<T*>(imageBase+rva); }

// The pattern's view of New Classic.
struct Game {
    char* boss;
    static char* Laser(int i) { return reinterpret_cast<char*>(imageBase+Rva::Lasers)+i*LaserStride; }
    Bow::LaserInfo LaserAt(int i) {
        char* l=Laser(i);
        return {at<uint8_t>(l,LaserInUse)!=0,at<uint8_t>(l,LaserState),at<int32_t>(l,LaserDuration),at<int32_t>(l,LaserTimer),
            at<float>(l,LaserAngle),at<float>(l,LaserStart),at<float>(l,LaserEnd),at<float>(l,LaserX),at<float>(l,LaserY)};
    }
    void FreeLaser(int i) { at<uint8_t>(Laser(i),LaserInUse)=0; }
    void AddLaserSpeed(int i,float v) { at<float>(Laser(i),LaserSpeed)+=v; }
    void SpawnLaser(const Bow::LaserShot& l) {
        char* s=boss+LaserShooter;
        at<int32_t>(s,0x00)=0;            // hitbox start
        at<int32_t>(s,0x04)=0;            // hitbox end delay
        at<float>(s,0x08)=l.speed;
        at<int16_t>(s,0x0c)=l.sprite;
        at<int16_t>(s,0x0e)=l.color;
        at<float>(s,0x10)=l.width;
        at<int32_t>(s,0x14)=0;            // flags
        at<float>(s,0x18)=l.offset;       // tail
        at<float>(s,0x1c)=l.offset;       // head
        at<float>(s,0x20)=l.x;
        at<float>(s,0x24)=l.y;
        at<float>(s,0x28)=0.0f;
        at<uint8_t>(s,0x2c)=1;            // absolute angle
        at<int32_t>(s,0x30)=0;            // no warning line: active at once
        at<int32_t>(s,0x34)=l.duration;
        at<int32_t>(s,0x38)=0;            // despawn
        at<float>(s,0x3c)=l.angle;
        at<float>(s,0x40)=l.length;
        reinterpret_cast<void*(*)(void*,void*)>(imageBase+Rva::SpawnLaser)(reinterpret_cast<void*>(imageBase+Rva::BulletManager),s);
    }
    void SpawnFragment(const Bow::FragmentShot& f) {
        char* s=boss+BulletShooter;
        at<uint32_t>(s,0x00)=0x200;       // play the shot sound, no spawn effect
        at<float>(s,0x04)=f.speed;
        at<float>(s,0x08)=f.speed;
        at<float>(s,0x0c)=f.x;
        at<float>(s,0x10)=f.y;
        at<float>(s,0x14)=0.0f;
        at<int16_t>(s,0x18)=1;
        at<int16_t>(s,0x1a)=1;
        memset(s+0x1c,0,16);              // ex ints
        at<int16_t>(s,0x2c)=f.sprite;
        at<int16_t>(s,0x2e)=f.color;
        at<uint16_t>(s,0x30)=1;           // fan at an absolute angle
        at<float>(s,0x34)=f.angle;
        at<float>(s,0x38)=0.0f;
        at<int32_t>(s,0x3c)=f.sound;
        memset(s+0x40,0,16);              // ex floats
        reinterpret_cast<int64_t(*)(void*,void*)>(imageBase+Rva::SpawnBullets)(reinterpret_cast<void*>(imageBase+Rva::BulletManager),s);
    }
    float BossX() { return at<float>(boss,Off::EnemyPosition); }
    float BossY() { return at<float>(boss,Off::EnemyPosition+4); }
    float& Origin(int slot) { return at<float>(boss,slot?EnemyF1:EnemyF0); }
    // EoSD's replay RNG, advanced the same way the ECL interpreter does.
    static uint16_t RandomU16() {
        auto& seed=game<uint16_t>(Rva::RandomSeed);
        uint16_t t=uint16_t((seed^0x9630)-0x6553);
        seed=uint16_t((t>>14)|(t<<2));
        ++game<uint32_t>(Rva::RandomCount);
        return seed;
    }
    float Random01() {
        uint32_t high=RandomU16(),low=RandomU16();
        return float((high<<16)|low)/4294967296.0f;
    }
    void PlaySound(int id) {
        if(game<uint8_t>(Rva::SeMute))return;
        auto queue=&game<int>(Rva::SeQueue);
        for(int i=0;i<3;++i) {
            if(queue[i]==id)return;
            if(queue[i]<0){queue[i]=id;return;}
        }
    }
};

const std::vector<uint8_t>& Script(bool death) {
    auto build=[](auto f){Ecl s;f(s);return s.Take();};
    // NC's spell-name font is pre-rendered with only the characters of its
    // own cards; 恨弓源三政 are missing from every style, so the banner shows
    // no name. The string is one NUL padded to 4 bytes.
    static const auto main=build([](Ecl& s){
        s.sprite=3;s.card=SpellId;
        HostScript(s,{std::string_view("\0",1),Bow::Life,Bow::TimeLimit,CenterX,128.0f,false,DeathSlot});
    });
    static const auto defeat=build(DeathScript);
    return death?defeat:main;
}

char* FindBoss(void* manager) {
    for(int i=0;i<256;++i) {
        char* enemy=static_cast<char*>(manager)+8+i*Off::EnemyStride;
        if((at<uint8_t>(enemy,Off::EnemyFlags)&0x80) && at<int32_t>(enemy,EnemyI7)==Magic)return enemy;
    }
    return nullptr;
}
}
bool InstallGenzanmiBow() {
    if(IsClassic()||!Rva::EclSubTable)return false;
    auto table=*reinterpret_cast<const uint8_t***>(imageBase+Rva::EclSubTable);
    if(!table)return false;
    MEMORY_BASIC_INFORMATION memory{};
    auto last=reinterpret_cast<const uint8_t*>(table+DeathSlot+1);
    if(!VirtualQuery(table,&memory,sizeof(memory))||memory.State!=MEM_COMMIT||
       last>static_cast<const uint8_t*>(memory.BaseAddress)+memory.RegionSize)return false;
    // Both entries must be real subs inside the loaded script before they are replaced.
    if(!table[MainSlot]||!table[DeathSlot])return false;
    table[MainSlot]=Script(false).data();
    table[DeathSlot]=Script(true).data();
    return true;
}

// Called on the game thread after every enemy update.
void UpdateGenzanmiBow(void* manager) {
    if(IsClassic()||!Rva::SpawnLaser||!manager)return;
    char* boss=FindBoss(manager);
    if(!boss)return;
    int choice=thPracParam.section==GenzanmiBow?thPracParam.phase:0;
    auto step=StepPhases(Bow::Rules,choice,at<int32_t>(boss,EnemyI4),at<int32_t>(boss,EnemyI5),at<int32_t>(boss,EnemyI6),
        at<int32_t>(boss,Off::EnemyLife),at<int32_t>(boss,EnemyTimer));
    if(step.kind==Step::Setup)game<int32_t>(Rva::SpellBonus)=Bow::Bonus;
    if(step.kind!=Step::Running)return;
    // ins_21 stops the old attack subs; ins_512(640) turns everything into items.
    if(step.changed)
        reinterpret_cast<void(*)(void*,bool)>(imageBase+Rva::CancelBullets)(reinterpret_cast<void*>(imageBase+Rva::BulletManager),true);
    Game g{boss};
    Bow::Run(g,step.phase,step.l);
}
}
