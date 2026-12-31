// Fabric 1.21.11 (intermediary names). Game actions run only at the START of Minecraft.tick.
#include <windows.h>
#include <jni.h>
#include <jvmti.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "game.h"
#include "modules.h"
#include "patch.h"
#include "shader.h"
#include "lyrics.h"

namespace {
JavaVM* vm; jvmtiEnv* ti; jmethodID tickMethod; jclass Hook; bool hooking, patched;
bool ready, tried, holdingJump; int delay, total;
jfieldID fHurt; int lastHurt;
jmethodID getInventory, doAttack; jfieldID fSlot; int returnSlot = -1; bool keyWasDown;
jmethodID getGamma; jfieldID fSwinging, fSwingTicks; jobject savedGamma; unsigned swingClock;
jmethodID eyeY, getPitch, setYaw, setPitch, canSee;
std::string error;
struct Pos { double x, y, z, dist; float yaw; int kind; }; // kind: 0 box, 1 zombie, 2 player
int savedFov; jfieldID fOptionValue; jmethodID setValue, valueOf; jclass Integer;
std::vector<Pos> targets;

jclass Minecraft, Player, Living, Entity, Mob, Animal, Zombie, Monster, Hand, Vec3, World, Manager, Options, Key, Option, Renderer, Camera;
jmethodID getInstance, attack, swing, cooldown, onGround, alive, getX, getY, getZ, entities, isPressed, setPressed,
    getVelocity, setVelocity, inWater, entityYaw, getFov, getValue, getCamera, iterator, hasNext, next, intValue;
jfieldID fPlayer, fManager, fTarget, fWorld, fScreen, fOptions, fRenderer, fForward, fJump, fSprint, fMainHand,
    fCamPos, fPitch, fYaw, fVx, fVy, fVz;

Module* Find(const char* name) {
    for (auto& c : g_categories) for (auto& m : c.modules) if (!strcmp(m.name, name)) return &m;
    return nullptr;
}

// FindClass cannot see Fabric's class loader, so search the loaded classes.
bool Connect(JNIEnv* env) {
    jint count = 0; jclass* loaded = nullptr;
    if (vm->GetEnv((void**)&ti, JVMTI_VERSION_1_2) != JNI_OK || ti->GetLoadedClasses(&count, &loaded) != 0) {
        error = "JVMTI unavailable"; return false;
    }
    auto cls = [&](const char* sig) -> jclass {
        jclass found = nullptr;
        for (jint i = 0; i < count && !found; ++i) {
            char* s = nullptr;
            if (ti->GetClassSignature(loaded[i], &s, nullptr) != 0) continue;
            if (!strcmp(s, sig)) found = (jclass)env->NewGlobalRef(loaded[i]);
            ti->Deallocate((unsigned char*)s);
        }
        if (!found && error.empty()) error = std::string("Missing class ") + sig;
        return found;
    };
#define C(v, n) v = cls("L" n ";"); if (!v) return false;
#define CHECK(v, n) if (!v) { env->ExceptionClear(); error = std::string("Missing name ") + n; return false; }
#define M(v, c, n, s) v = env->GetMethodID(c, n, s); CHECK(v, n)
#define F(v, c, n, s) v = env->GetFieldID(c, n, s); CHECK(v, n)
    C(Minecraft, "net/minecraft/class_310") C(Player, "net/minecraft/class_1657") C(Living, "net/minecraft/class_1309")
    C(Entity, "net/minecraft/class_1297") C(Mob, "net/minecraft/class_1308") C(Animal, "net/minecraft/class_1429")
    C(Zombie, "net/minecraft/class_1642") C(Monster, "net/minecraft/class_1569") C(Hand, "net/minecraft/class_1268")
    C(Vec3, "net/minecraft/class_243") C(World, "net/minecraft/class_638") C(Manager, "net/minecraft/class_636")
    C(Options, "net/minecraft/class_315") C(Key, "net/minecraft/class_304") C(Option, "net/minecraft/class_7172")
    C(Renderer, "net/minecraft/class_757") C(Camera, "net/minecraft/class_4184")
    ti->Deallocate((unsigned char*)loaded);
    getInstance = env->GetStaticMethodID(Minecraft, "method_1551", "()Lnet/minecraft/class_310;"); CHECK(getInstance, "method_1551")
    fMainHand = env->GetStaticFieldID(Hand, "field_5808", "Lnet/minecraft/class_1268;"); CHECK(fMainHand, "field_5808")
    F(fPlayer, Minecraft, "field_1724", "Lnet/minecraft/class_746;") F(fManager, Minecraft, "field_1761", "Lnet/minecraft/class_636;")
    F(fTarget, Minecraft, "field_1692", "Lnet/minecraft/class_1297;") F(fWorld, Minecraft, "field_1687", "Lnet/minecraft/class_638;")
    F(fScreen, Minecraft, "field_1755", "Lnet/minecraft/class_437;") F(fOptions, Minecraft, "field_1690", "Lnet/minecraft/class_315;")
    F(fRenderer, Minecraft, "field_1773", "Lnet/minecraft/class_757;")
    F(fForward, Options, "field_1894", "Lnet/minecraft/class_304;") F(fJump, Options, "field_1903", "Lnet/minecraft/class_304;") F(fSprint, Options, "field_1867", "Lnet/minecraft/class_304;")
    F(fCamPos, Camera, "field_18712", "Lnet/minecraft/class_243;") F(fPitch, Camera, "field_18717", "F") F(fYaw, Camera, "field_18718", "F")
    F(fVx, Vec3, "field_1352", "D") F(fVy, Vec3, "field_1351", "D") F(fVz, Vec3, "field_1350", "D")
    M(attack, Manager, "method_2918", "(Lnet/minecraft/class_1657;Lnet/minecraft/class_1297;)V")
    M(swing, Living, "method_6104", "(Lnet/minecraft/class_1268;)V") M(cooldown, Player, "method_7261", "(F)F")
    M(onGround, Entity, "method_24828", "()Z") M(alive, Entity, "method_5805", "()Z")
    M(getX, Entity, "method_23317", "()D") M(getY, Entity, "method_23318", "()D") M(getZ, Entity, "method_23321", "()D")
    M(entities, World, "method_18112", "()Ljava/lang/Iterable;")
    M(isPressed, Key, "method_1434", "()Z") M(setPressed, Key, "method_23481", "(Z)V")
    M(getVelocity, Entity, "method_18798", "()Lnet/minecraft/class_243;") M(setVelocity, Entity, "method_18800", "(DDD)V")
    M(inWater, Entity, "method_5799", "()Z") M(entityYaw, Entity, "method_36454", "()F")
    M(getFov, Options, "method_41808", "()Lnet/minecraft/class_7172;") M(getValue, Option, "method_41753", "()Ljava/lang/Object;")
    M(getCamera, Renderer, "method_19418", "()Lnet/minecraft/class_4184;")
    M(iterator, env->FindClass("java/lang/Iterable"), "iterator", "()Ljava/util/Iterator;")
    M(hasNext, env->FindClass("java/util/Iterator"), "hasNext", "()Z")
    M(next, env->FindClass("java/util/Iterator"), "next", "()Ljava/lang/Object;")
    M(intValue, env->FindClass("java/lang/Integer"), "intValue", "()I")
    Integer = (jclass)env->NewGlobalRef(env->FindClass("java/lang/Integer"));
    valueOf = env->GetStaticMethodID(Integer, "valueOf", "(I)Ljava/lang/Integer;");
    M(setValue, Option, "method_41748", "(Ljava/lang/Object;)V")
    fOptionValue = env->GetFieldID(Option, "field_37868", "Ljava/lang/Object;"); // optional: allows FOV above 110
    if (!fOptionValue) env->ExceptionClear();
    M(eyeY, Entity, "method_23320", "()D") M(getPitch, Entity, "method_36455", "()F")
    M(setYaw, Entity, "method_36456", "(F)V") M(setPitch, Entity, "method_36457", "(F)V")
    canSee = env->GetMethodID(Living, "method_6057", "(Lnet/minecraft/class_1297;)Z"); // optional wall check
    if (!canSee) env->ExceptionClear();
    // Optional: a wrong name here only disables that one module.
    getGamma = env->GetMethodID(Options, "method_42473", "()Lnet/minecraft/class_7172;");
    if (!getGamma) env->ExceptionClear();
    fSwinging = env->GetFieldID(Living, "field_6252", "Z");
    if (!fSwinging) env->ExceptionClear();
    fSwingTicks = env->GetFieldID(Living, "field_6279", "I");
    if (!fSwingTicks) env->ExceptionClear();
    getInventory = env->GetMethodID(Player, "method_31548", "()Lnet/minecraft/class_1661;");
    if (!getInventory) env->ExceptionClear();
    doAttack = env->GetMethodID(Minecraft, "method_1536", "()Z");
    if (!doAttack) env->ExceptionClear();
    jclass inventoryClass = nullptr; // found through the method's return type
    if (getInventory) {
        jobject reflected = env->ToReflectedMethod(Player, getInventory, JNI_FALSE);
        inventoryClass = (jclass)env->CallObjectMethod(reflected,
            env->GetMethodID(env->GetObjectClass(reflected), "getReturnType", "()Ljava/lang/Class;"));
    }
    if (inventoryClass) fSlot = env->GetFieldID(inventoryClass, "field_7545", "I");
    if (!fSlot) env->ExceptionClear();
    fHurt = env->GetFieldID(Living, "field_6235", "I");
    if (!fHurt) env->ExceptionClear();
    M(tickMethod, Minecraft, "method_1574", "()V")
    return true;
}

// Writes the field directly to get past the 30-110 limit.
void SetFov(JNIEnv* env, jobject options, int fov) {
    jobject option = env->CallObjectMethod(options, getFov);
    jobject boxed = env->CallStaticObjectMethod(Integer, valueOf, fov);
    if (fOptionValue) env->SetObjectField(option, fOptionValue, boxed);
    else env->CallVoidMethod(option, setValue, boxed);
}

// Turns part of the way toward the target closest to the crosshair, once per tick.
void AimAssist(JNIEnv* env, jobject player, jobject world) {
    Module* aim = Find("Aim Assist");
    if (!aim || !aim->enabled) return;
    auto& s = aim->settings; // hold, range, smoothness, targets, max angle
    if (s[0].value > 0 && !(GetAsyncKeyState(VK_RBUTTON) & 0x8000)) return;
    const double deg = 57.29577951;
    double px = env->CallDoubleMethod(player, getX), py = env->CallDoubleMethod(player, eyeY), pz = env->CallDoubleMethod(player, getZ);
    float yaw = env->CallFloatMethod(player, entityYaw), pitch = env->CallFloatMethod(player, getPitch);
    double best = s[4].value, turnYaw = 0, turnPitch = 0;
    jobject it = env->CallObjectMethod(env->CallObjectMethod(world, entities), iterator);
    while (env->CallBooleanMethod(it, hasNext)) {
        jobject e = env->CallObjectMethod(it, next);
        unsigned bit = env->IsInstanceOf(e, Player) ? 1 : env->IsInstanceOf(e, Animal) ? 4 : env->IsInstanceOf(e, Mob) ? 2 : 0;
        if ((s[3].mask & bit) && !env->IsSameObject(e, player) && env->CallBooleanMethod(e, alive)) {
            double dx = env->CallDoubleMethod(e, getX) - px, dz = env->CallDoubleMethod(e, getZ) - pz;
            double dy = env->CallDoubleMethod(e, eyeY) - 0.3 - py;
            double flat = std::sqrt(dx * dx + dz * dz);
            double y = std::remainder(std::atan2(dz, dx) * deg - 90 - yaw, 360.0);
            double p = -std::atan2(dy, flat) * deg - pitch;
            double angle = std::sqrt(y * y + p * p);
            if (angle < best && std::sqrt(flat * flat + dy * dy) <= s[1].value
                && (!canSee || env->CallBooleanMethod(player, canSee, e))) {
                best = angle; turnYaw = y; turnPitch = p;
            }
        }
        env->DeleteLocalRef(e);
    }
    if (best >= s[4].value) return;
    double part = 1.0 / (std::max)(1.0f, s[2].value);
    env->CallVoidMethod(player, setYaw, float(yaw + turnYaw * part));
    env->CallVoidMethod(player, setPitch, float(std::clamp(pitch + turnPitch * part, -90.0, 90.0)));
}

// Hits the nearest selected target in range whenever the attack is charged.
void KillAura(JNIEnv* env, jobject mc, jobject player, jobject world) {
    Module* aura = Find("Kill Aura");
    if (!aura || !aura->enabled || env->CallFloatMethod(player, cooldown, 0.0f) < 1.0f) return;
    auto& s = aura->settings; // range, attack behind, targets
    double px = env->CallDoubleMethod(player, getX), py = env->CallDoubleMethod(player, eyeY), pz = env->CallDoubleMethod(player, getZ);
    float yaw = env->CallFloatMethod(player, entityYaw);
    double best = s[0].value;
    jobject target = nullptr;
    jobject it = env->CallObjectMethod(env->CallObjectMethod(world, entities), iterator);
    while (env->CallBooleanMethod(it, hasNext)) {
        jobject e = env->CallObjectMethod(it, next);
        unsigned bit = env->IsInstanceOf(e, Player) ? 1 : env->IsInstanceOf(e, Animal) ? 4 : env->IsInstanceOf(e, Mob) ? 2 : 0;
        bool keep = false;
        if ((s[2].mask & bit) && !env->IsSameObject(e, player) && env->CallBooleanMethod(e, alive)) {
            double dx = env->CallDoubleMethod(e, getX) - px, dz = env->CallDoubleMethod(e, getZ) - pz;
            double dy = env->CallDoubleMethod(e, eyeY) - 0.3 - py;
            double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            double turn = std::remainder(std::atan2(dz, dx) * 57.29577951 - 90 - yaw, 360.0);
            if (dist <= best && (s[1].value > 0 || std::fabs(turn) <= 90)
                && (!canSee || env->CallBooleanMethod(player, canSee, e))) {
                best = dist; keep = true;
                if (target) env->DeleteLocalRef(target);
                target = e;
            }
        }
        if (!keep) env->DeleteLocalRef(e);
    }
    if (!target) return;
    env->CallVoidMethod(env->GetObjectField(mc, fManager), attack, player, target);
    env->CallVoidMethod(player, swing, env->GetStaticObjectField(Hand, fMainHand));
}

// The living entity the crosshair points at within reach, for distances past vanilla's 3 blocks.
jobject LookedAt(JNIEnv* env, jobject player, jobject world, double reach) {
    const double rad = 0.01745329251;
    double px = env->CallDoubleMethod(player, getX), py = env->CallDoubleMethod(player, eyeY), pz = env->CallDoubleMethod(player, getZ);
    double yaw = env->CallFloatMethod(player, entityYaw) * rad, pitch = env->CallFloatMethod(player, getPitch) * rad;
    double dir[3] = {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    double eye[3] = {px, py, pz}, best = reach;
    jobject found = nullptr;
    jobject it = env->CallObjectMethod(env->CallObjectMethod(world, entities), iterator);
    while (env->CallBooleanMethod(it, hasNext)) {
        jobject e = env->CallObjectMethod(it, next);
        bool keep = false;
        if (env->IsInstanceOf(e, Living) && !env->IsSameObject(e, player) && env->CallBooleanMethod(e, alive)) {
            double x = env->CallDoubleMethod(e, getX), y = env->CallDoubleMethod(e, getY), z = env->CallDoubleMethod(e, getZ);
            double lo[3] = {x - 0.35, y, z - 0.35}, hi[3] = {x + 0.35, env->CallDoubleMethod(e, eyeY) + 0.3, z + 0.35};
            double enter = 0, leave = best; // ray against the entity's box
            for (int i = 0; i < 3; ++i) {
                double d = std::fabs(dir[i]) < 1e-6 ? 1e-6 : dir[i];
                double a = (lo[i] - eye[i]) / d, b = (hi[i] - eye[i]) / d;
                if (a > b) std::swap(a, b);
                if (a > enter) enter = a;
                if (b < leave) leave = b;
            }
            if (enter <= leave && (!canSee || env->CallBooleanMethod(player, canSee, e))) {
                best = enter; keep = true;
                if (found) env->DeleteLocalRef(found);
                found = e;
            }
        }
        if (!keep) env->DeleteLocalRef(e);
    }
    return found;
}


void RestoreGamma(JNIEnv* env, jobject options) {
    if (!savedGamma) return;
    env->SetObjectField(env->CallObjectMethod(options, getGamma), fOptionValue, savedGamma);
    env->DeleteGlobalRef(savedGamma);
    savedGamma = nullptr;
}

void Visuals(JNIEnv* env, jobject player, jobject options) {
    if (Find("Full Bright")->enabled && getGamma && fOptionValue) {
        jobject option = env->CallObjectMethod(options, getGamma);
        if (!savedGamma) savedGamma = env->NewGlobalRef(env->GetObjectField(option, fOptionValue));
        jclass boxed = env->FindClass("java/lang/Double");
        env->SetObjectField(option, fOptionValue, env->CallStaticObjectMethod(boxed,
            env->GetStaticMethodID(boxed, "valueOf", "(D)Ljava/lang/Double;"), 16.0));
    } else RestoreGamma(env, options);

    // Holds the swing animation back on most ticks. Only changes what you see.
    Module* slow = Find("Slow Swing");
    if (slow->enabled && fSwinging && fSwingTicks && env->GetBooleanField(player, fSwinging)
        && ++swingClock % unsigned(slow->settings[0].value + 0.5f) != 0) {
        int ticks = env->GetIntField(player, fSwingTicks);
        if (ticks >= 0) env->SetIntField(player, fSwingTicks, ticks - 1);
    }
}

// Key press: select the spear and attack in the same tick, then go back on the next one.
void SpearSwap(JNIEnv* env, jobject mc, jobject player, bool screen) {
    Module* swap = Find("Spear Swap");
    if (!swap || !getInventory || !doAttack || !fSlot) return;
    jobject inventory = env->CallObjectMethod(player, getInventory);
    if (returnSlot >= 0) { env->SetIntField(inventory, fSlot, returnSlot); returnSlot = -1; }
    int key = int(swap->settings[1].value); // chosen in the menu
    bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
    bool pressed = down && !keyWasDown;
    keyWasDown = down;
    if (!swap->enabled || screen || !pressed) return;
    int current = env->GetIntField(inventory, fSlot);
    if (swap->settings[2].value > 0) returnSlot = current;
    env->SetIntField(inventory, fSlot, int(swap->settings[0].value + 0.5f) - 1);
    env->CallBooleanMethod(mc, doAttack); // the game's own left-click attack
}

// Shrinks your velocity on the first tick of a hit.
void AntiKnockback(JNIEnv* env, jobject player) {
    Module* anti = Find("Anti Knockback");
    if (!anti || !fHurt) return;
    int hurt = env->GetIntField(player, fHurt);
    if (anti->enabled && hurt > lastHurt) {
        double side = anti->settings[0].value / 100.0, up = anti->settings[1].value / 100.0;
        jobject v = env->CallObjectMethod(player, getVelocity);
        env->CallVoidMethod(player, setVelocity, env->GetDoubleField(v, fVx) * side,
            env->GetDoubleField(v, fVy) * up, env->GetDoubleField(v, fVz) * side);
    }
    lastHurt = hurt;
}

void Tick(JNIEnv* env) {
    jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
    jobject player = env->GetObjectField(mc, fPlayer), world = env->GetObjectField(mc, fWorld);
    targets.clear(); total = 0;
    if (!player || !world) return;
    bool screen = env->GetObjectField(mc, fScreen) != nullptr;
    jobject options = env->GetObjectField(mc, fOptions);

    AntiKnockback(env, player);
    Visuals(env, player, options);
    SpearSwap(env, mc, player, screen);

    Module* custom = Find("Custom FOV");
    if (custom->enabled) {
        if (!savedFov) savedFov = env->CallIntMethod(env->CallObjectMethod(env->CallObjectMethod(options, getFov), getValue), intValue);
        SetFov(env, options, int(custom->settings[0].value));
    } else if (savedFov) { SetFov(env, options, savedFov); savedFov = 0; }

    // Bunny hop: hold Space while walking forward.
    jobject jump = env->GetObjectField(options, fJump), sprint = env->GetObjectField(options, fSprint);
    Module* bhop = Find("Bunny Hop");
    bool hop = bhop->enabled && !screen && (GetAsyncKeyState(VK_SPACE) & 0x8000)
        && env->CallBooleanMethod(env->GetObjectField(options, fForward), isPressed)
        && !env->CallBooleanMethod(player, inWater);
    if (hop) {
        bool ground = env->CallBooleanMethod(player, onGround);
        env->CallVoidMethod(sprint, setPressed, JNI_TRUE);
        env->CallVoidMethod(jump, setPressed, (jboolean)ground); // releasing skips the jump delay
        if (!ground && bhop->settings[0].value > 0) {
            double speed = bhop->settings[1].value / 20.0; // blocks per tick
            double yaw = env->CallFloatMethod(player, entityYaw) * 0.01745329251;
            jobject v = env->CallObjectMethod(player, getVelocity);
            env->CallVoidMethod(player, setVelocity, -std::sin(yaw) * speed, env->GetDoubleField(v, fVy), std::cos(yaw) * speed);
        }
        holdingJump = true;
    } else if (holdingJump) {
        env->CallVoidMethod(jump, setPressed, (jboolean)((GetAsyncKeyState(VK_SPACE) & 0x8000) != 0));
        env->CallVoidMethod(sprint, setPressed, JNI_FALSE);
        holdingJump = false;
    }

    if (!screen) { AimAssist(env, player, world); KillAura(env, mc, player, world); }

    Module* trigger = Find("Trigger Bot");
    static bool toggleWasDown = false;
    bool toggleDown = (GetAsyncKeyState(int(trigger->settings[3].value)) & 0x8000) != 0;
    // MouseDrawCursor is on while the Controller menu is open, such as when rebinding.
    if (toggleDown && !toggleWasDown && !screen && !ImGui::GetIO().MouseDrawCursor) trigger->enabled = !trigger->enabled;
    toggleWasDown = toggleDown;
    if (delay > 0) --delay;
    jobject target = env->GetObjectField(mc, fTarget);
    double reach = 3.0 + trigger->settings[2].value;
    if (trigger->enabled && !screen && delay == 0 && reach > 3.05 && (!target || !env->IsInstanceOf(target, Living)))
        target = LookedAt(env, player, world, reach);
    if (trigger->enabled && !screen && target && delay == 0 && env->IsInstanceOf(target, Living)
        && env->CallBooleanMethod(target, alive) && env->CallFloatMethod(player, cooldown, 0.0f) >= 1.0f) {
        unsigned mask = trigger->settings[1].mask;
        bool wanted = env->IsInstanceOf(target, Player) ? (mask & 1)
            : env->IsInstanceOf(target, Animal) ? (mask & 4) : env->IsInstanceOf(target, Mob) && (mask & 2);
        if (wanted) {
            env->CallVoidMethod(env->GetObjectField(mc, fManager), attack, player, target);
            env->CallVoidMethod(player, swing, env->GetStaticObjectField(Hand, fMainHand));
            delay = int(trigger->settings[0].value + 0.5f) + 1;
        }
    }

    
    Module* esp = Find("ESP");
    if (!esp->enabled) return;
    int mode = int(esp->settings[0].value);
    jclass filter = mode == 0 ? Zombie : mode == 1 ? Monster : Living;
    double px = env->CallDoubleMethod(player, getX), py = env->CallDoubleMethod(player, getY), pz = env->CallDoubleMethod(player, getZ);
    jobject it = env->CallObjectMethod(env->CallObjectMethod(world, entities), iterator);
    while (env->CallBooleanMethod(it, hasNext)) {
        jobject e = env->CallObjectMethod(it, next);
        if (env->IsInstanceOf(e, filter) && !env->IsSameObject(e, player)) {
            Pos p{env->CallDoubleMethod(e, getX), env->CallDoubleMethod(e, getY), env->CallDoubleMethod(e, getZ), 0};
            p.yaw = env->CallFloatMethod(e, entityYaw);
            p.kind = env->IsInstanceOf(e, Zombie) ? 1 : env->IsInstanceOf(e, Player) ? 2 : 0;
            p.dist = std::sqrt((p.x - px) * (p.x - px) + (p.y - py) * (p.y - py) + (p.z - pz) * (p.z - pz));
            targets.push_back(p);
        }
        env->DeleteLocalRef(e);
    }
    total = int(targets.size());
    if (targets.size() > 300) { // Only draw the nearest, or the game would crawl.
        std::nth_element(targets.begin(), targets.begin() + 300, targets.end(), [](const Pos& a, const Pos& b) { return a.dist < b.dist; });
        targets.resize(300);
    }
}

// Called by the first instruction of Minecraft.tick.
void JNICALL HookTick(JNIEnv* env, jclass) {
    if (env->PushLocalFrame(64) != 0) return;
    Tick(env);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

void JNICALL OnClassLoad(jvmtiEnv* t, JNIEnv*, jclass, jobject, const char* name, jobject, jint,
                         const unsigned char* data, jint* newLength, unsigned char** newData) {
    if (!hooking || !name || strcmp(name, "net/minecraft/class_310")) return;
    patch::Bytes out = patch::tickCall(data, "method_1574");
    if (out.empty() || t->Allocate(jlong(out.size()), newData) != 0) return;
    memcpy(*newData, out.data(), out.size());
    *newLength = jint(out.size());
    patched = true;
}

// Breakpoints cannot be added to a running game, so rewrite tick with retransformation.
bool Install(JNIEnv* env) {
    jint count = 0; jclass* loaded = nullptr;
    if (ti->GetLoadedClasses(&count, &loaded) != 0) return false;
    for (jint i = 0; i < count && !Hook; ++i) { // left over from an earlier injection
        char* sig = nullptr;
        if (ti->GetClassSignature(loaded[i], &sig, nullptr) != 0) continue;
        if (!strcmp(sig, "LControllerHook;")) Hook = (jclass)env->NewGlobalRef(loaded[i]);
        ti->Deallocate((unsigned char*)sig);
    }
    ti->Deallocate((unsigned char*)loaded);
    if (!Hook) {
        jobject loader = nullptr;
        ti->GetClassLoader(Minecraft, &loader);
        patch::Bytes bytes = patch::hookClass();
        jclass made = env->DefineClass("ControllerHook", loader, (const jbyte*)bytes.data(), jsize(bytes.size()));
        if (!made) { env->ExceptionClear(); error = "Could not create the hook class"; return false; }
        Hook = (jclass)env->NewGlobalRef(made);
    }
    JNINativeMethod native{(char*)"tick", (char*)"()V", (void*)HookTick};
    jvmtiCapabilities caps{}; caps.can_retransform_classes = 1;
    jvmtiEventCallbacks cb{}; cb.ClassFileLoadHook = OnClassLoad;
    hooking = true;
    int code = env->RegisterNatives(Hook, &native, 1);
    if (!code) code = ti->AddCapabilities(&caps);
    if (!code) code = ti->SetEventCallbacks(&cb, sizeof cb);
    if (!code) code = ti->SetEventNotificationMode(JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
    if (!code) code = ti->RetransformClasses(1, &Minecraft);
    if (code || !patched) { error = "Could not hook the game tick, code " + std::to_string(code); return false; }
    return true;
}

// Where the camera looks, for the sky and rain effects.
void UpdateCamera(JNIEnv* env) {
    shader::camera.inWorld = false;
    if (env->PushLocalFrame(16) != 0) return;
    jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
    if (env->GetObjectField(mc, fPlayer)) {
        jobject cam = env->CallObjectMethod(env->GetObjectField(mc, fRenderer), getCamera);
        jobject option = env->CallObjectMethod(env->GetObjectField(mc, fOptions), getFov);
        shader::camera = {env->GetFloatField(cam, fYaw), env->GetFloatField(cam, fPitch),
            float(env->CallIntMethod(env->CallObjectMethod(option, getValue), intValue)), true};
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

void DrawEsp(JNIEnv* env) {
    if (!Find("ESP")->enabled || env->PushLocalFrame(32) != 0) return;
    jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
    if (env->GetObjectField(mc, fPlayer)) {
        jobject cam = env->CallObjectMethod(env->GetObjectField(mc, fRenderer), getCamera);
        jobject pos = env->GetObjectField(cam, fCamPos);
        jobject fovOption = env->CallObjectMethod(env->GetObjectField(mc, fOptions), getFov);
        float fov = float(env->CallIntMethod(env->CallObjectMethod(fovOption, getValue), intValue));
        double cx = env->GetDoubleField(pos, fVx), cy = env->GetDoubleField(pos, fVy), cz = env->GetDoubleField(pos, fVz);
        const double rad = 0.01745329251;
        double yaw = env->GetFloatField(cam, fYaw) * rad, pit = env->GetFloatField(cam, fPitch) * rad;
        double sy = std::sin(yaw), cyw = std::cos(yaw), sp = std::sin(pit), cp = std::cos(pit);
        ImVec2 size = ImGui::GetIO().DisplaySize;
        double focal = size.y / 2 / std::tan(fov * rad / 2);
        auto project = [&](double x, double y, double z, ImVec2& out) {
            double dx = x - cx, dy = y - cy, dz = z - cz;
            double depth = -dx * sy * cp - dy * sp + dz * cyw * cp;
            if (depth < 0.1) return false;
            double right = -dx * cyw - dz * sy;
            double up = -dx * sy * sp + dy * cp + dz * cyw * sp;
            out = {float(size.x / 2 + right * focal / depth), float(size.y / 2 - up * focal / depth)};
            return true;
        };
        ImDrawList* d = ImGui::GetBackgroundDrawList();
        for (auto& t : targets) {
            ImVec2 feet, head;
            if (!project(t.x, t.y, t.z, feet) || !project(t.x, t.y + 1.95, t.z, head)) continue;
            const ImU32 color = IM_COL32(196, 112, 255, 255);
            if (t.kind == 0) {
                float w = (feet.y - head.y) * 0.25f;
                d->AddRect({head.x - w, head.y}, {head.x + w, feet.y}, color, 2, 0, 1.5f);
            } else {
                double a = t.yaw * rad, fx = -std::sin(a), fz = std::cos(a), rx = -std::cos(a), rz = -std::sin(a);
                // Bone from (right, height, forward) to (right, height, forward).
                auto bone = [&](double r1, double h1, double f1, double r2, double h2, double f2) {
                    ImVec2 p, q;
                    if (project(t.x + rx * r1 + fx * f1, t.y + h1, t.z + rz * r1 + fz * f1, p)
                        && project(t.x + rx * r2 + fx * f2, t.y + h2, t.z + rz * r2 + fz * f2, q))
                        d->AddLine(p, q, color, 1.5f);
                };
                bone(0, 1.5, 0, 0, 0.75, 0);                 // spine
                bone(-0.35, 1.4, 0, 0.35, 1.4, 0);           // shoulders
                bone(-0.13, 0.75, 0, 0.13, 0.75, 0);         // hips
                for (double side : {-1.0, 1.0}) {
                    bone(0.13 * side, 0.75, 0, 0.15 * side, 0, 0);
                    if (t.kind == 1) bone(0.35 * side, 1.4, 0, 0.35 * side, 1.35, 0.65); // zombie arms reach out
                    else bone(0.35 * side, 1.4, 0, 0.4 * side, 0.75, 0);
                }
                ImVec2 skull, neck;
                if (project(t.x, t.y + 1.72, t.z, skull) && project(t.x, t.y + 1.5, t.z, neck))
                    d->AddCircle(skull, std::fabs(neck.y - skull.y), color, 0, 1.5f);
            }
            char text[16]; std::snprintf(text, sizeof text, "%.0fm", t.dist);
           d->AddText(
    ImVec2(head.x - ImGui::CalcTextSize(text).x * 0.5f, head.y - 18.0f),
    IM_COL32_WHITE,
    text
);
        }
        char text[64]; std::snprintf(text, sizeof text, "ESP: %d loaded", total);
        d->AddText({10, 10}, IM_COL32_WHITE, text);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

// Active modules slide in from the right; coordinates and FPS sit bottom right.
void DrawHud(JNIEnv* env) {
    Module* hud = Find("HUD");
    if (!hud || !hud->enabled || env->PushLocalFrame(16) != 0) return;
    static std::vector<float> anim;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    float dt = ImGui::GetIO().DeltaTime, time = float(ImGui::GetTime()), y = 8;
    size_t i = 0;
    for (auto& c : g_categories) for (auto& m : c.modules) {
        if (i >= anim.size()) anim.push_back(0);
        float& a = anim[i++];
        a += ((m.enabled ? 1.f : 0.f) - a) * (std::min)(1.f, dt * 12);
        if (a < 0.02f || &m == hud) continue;
        ImVec2 size = ImGui::CalcTextSize(m.name);
        float x = screen.x - (size.x + 14) * a;
        float wave = 0.5f + 0.5f * std::sin(time * 2 + y * 0.03f); // violet to pink
        ImU32 color = IM_COL32(int(140 + 115 * wave), 110, 255 - int(70 * wave), int(255 * a));
        d->AddRectFilled({x - 8, y}, {screen.x, y + size.y + 4}, IM_COL32(0, 0, 0, int(170 * a)), 4);
        d->AddRectFilled({screen.x - 3, y}, {screen.x, y + size.y + 4}, color);
        d->AddText({x, y + 2}, color, m.name);
        y += (size.y + 4) * a;
    }
    jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
    jobject player = env->GetObjectField(mc, fPlayer);
    if (player && hud->settings[0].value > 0) {
        char text[96];
        std::snprintf(text, sizeof text, "XYZ %.0f %.0f %.0f   %.0f FPS", env->CallDoubleMethod(player, getX),
            env->CallDoubleMethod(player, getY), env->CallDoubleMethod(player, getZ), ImGui::GetIO().Framerate);
        ImVec2 size = ImGui::CalcTextSize(text);
        d->AddText({screen.x - size.x - 10, screen.y - size.y - 8}, IM_COL32(235, 225, 255, 255), text);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}
} // namespace

void game::Frame() {
    JNIEnv* env = nullptr;
    if (!vm) {
        auto created = (jint(JNICALL*)(JavaVM**, jsize, jsize*))GetProcAddress(GetModuleHandleW(L"jvm.dll"), "JNI_GetCreatedJavaVMs");
        jsize n = 0;
        if (!created || created(&vm, 1, &n) != JNI_OK || n == 0) { vm = nullptr; return; }
    }
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_8) != JNI_OK) return;
    static ULONGLONG lastTry = 0;
    if (!ready && !tried && GetTickCount64() - lastTry > 2000) {
        lastTry = GetTickCount64();
        error.clear();
        if (env->PushLocalFrame(64) == 0) { ready = Connect(env); env->PopLocalFrame(nullptr); }
        if (ready) {
            tried = true;
            if (env->PushLocalFrame(64) == 0) { ready = Install(env); env->PopLocalFrame(nullptr); }
        }
    }
    lyrics::Draw(Find("Spotify Lyrics")->enabled);
    if (ready) { UpdateCamera(env); DrawEsp(env); DrawHud(env); }
    else ImGui::GetForegroundDrawList()->AddText({10, 30}, IM_COL32(255, 90, 90, 255), error.c_str());
}

void game::Shutdown() {
    lyrics::Stop();
    JNIEnv* env = nullptr;
    if (!ti || !vm || vm->GetEnv((void**)&env, JNI_VERSION_1_8) != JNI_OK) return;
    if (hooking) { // Retransforming without the patch restores the original tick.
        hooking = false;
        ti->RetransformClasses(1, &Minecraft);
        ti->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
        env->UnregisterNatives(Hook);
    }
    if (ready) {
        if (savedGamma && env->PushLocalFrame(16) == 0) {
            jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
            RestoreGamma(env, env->GetObjectField(mc, fOptions));
            env->PopLocalFrame(nullptr);
        }
        if (savedFov && env->PushLocalFrame(16) == 0) {
            jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
            SetFov(env, env->GetObjectField(mc, fOptions), savedFov);
            env->PopLocalFrame(nullptr);
        }
        if (holdingJump) {
            jobject mc = env->CallStaticObjectMethod(Minecraft, getInstance);
            env->CallVoidMethod(env->GetObjectField(env->GetObjectField(mc, fOptions), fJump), setPressed, JNI_FALSE);
        }
        ready = false;
    }
    ti->DisposeEnvironment();
}
