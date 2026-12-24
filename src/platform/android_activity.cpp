#include "android_activity.h"

#include <SDL3/SDL.h>

// Android's activity for the rest of piccolo (android_activity.h). The first
// half is Android's, the second what the other platforms answer.

#if defined(SDL_PLATFORM_ANDROID)

#include <jni.h>

// What was asked or told once. One activity per process, so one of these.
struct ActivityState
{
    bool share_known = false;   // can_share was asked (the installed apps rarely change while piccolo runs)
    bool can_share = false;
    bool back_told = false;     // the activity knows who gets the gamepad's BACK
    bool back_menus = false;    // ... as it was told
};
static ActivityState g_activity;

// Calls the activity's `method`, one that returns a boolean, and gives its
// answer. False too when there is no activity, no such method, or it threw.
static bool call_bool(const char* method, const char* signature, const jvalue* arguments)
{
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr)
    {
        return false;
    }
    bool answer = false;
    jclass type = env->GetObjectClass(activity);
    jmethodID id = env->GetMethodID(type, method, signature);
    if (id != nullptr)
    {
        answer = env->CallBooleanMethodA(activity, id, arguments) == JNI_TRUE;
    }
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        answer = false;
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return answer;
}

bool android_activity_to_background()
{
    // Activity.moveTaskToBack(true): the task (piccolo) goes behind the
    // others, kept running; SDL then sends DID_ENTER_BACKGROUND as for HOME.
    jvalue non_root = {};
    non_root.z = JNI_TRUE;
    bool moved = call_bool("moveTaskToBack", "(Z)Z", &non_root);
    if (!moved)
    {
        SDL_Log("Back: the app couldn't go to the background");
    }
    return moved;
}

bool android_activity_has_keyboard()
{
    return call_bool("hasKeyboard", "()Z", nullptr);
}

bool android_activity_can_share()
{
    if (!g_activity.share_known && SDL_GetAndroidJNIEnv() != nullptr)
    {
        g_activity.can_share = call_bool("canShareText", "()Z", nullptr);
        g_activity.share_known = true;
    }
    return g_activity.can_share;
}

bool android_activity_share_text(const char* text)
{
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jstring value = env != nullptr ? env->NewStringUTF(text) : nullptr;
    if (value == nullptr)
    {
        if (env != nullptr && env->ExceptionCheck())
        {
            env->ExceptionClear();
        }
        return false;
    }
    jvalue argument = {};
    argument.l = value;
    bool asked = call_bool("shareText", "(Ljava/lang/String;)Z", &argument);
    env->DeleteLocalRef(value);
    return asked;
}

void android_activity_gamepad_back(bool menus)
{
    constexpr Uint32 COMMAND_GAMEPAD_BACK = 0x8001;   // PiccoloActivity.COMMAND_GAMEPAD_BACK
    if ((!g_activity.back_told || g_activity.back_menus != menus) &&
        SDL_SendAndroidMessage(COMMAND_GAMEPAD_BACK, menus ? 1 : 0))
    {
        g_activity.back_told = true;
        g_activity.back_menus = menus;
    }
}

bool android_activity_set_native_panel(bool native)
{
    constexpr Uint32 COMMAND_NATIVE_PANEL = 0x8002;   // PiccoloActivity.COMMAND_NATIVE_PANEL
    return SDL_SendAndroidMessage(COMMAND_NATIVE_PANEL, native ? 1 : 0);
}

bool android_activity_panel_differs()
{
    return call_bool("panelDiffers", "()Z", nullptr);
}

#else

bool android_activity_to_background()
{
    return false;
}

bool android_activity_has_keyboard()
{
    return SDL_HasKeyboard();
}

bool android_activity_can_share()
{
    return false;
}

bool android_activity_share_text(const char* text)
{
    (void)text;
    return false;
}

void android_activity_gamepad_back(bool menus)
{
    (void)menus;
}

bool android_activity_set_native_panel(bool native)
{
    (void)native;
    return false;
}

bool android_activity_panel_differs()
{
    return false;
}

#endif
