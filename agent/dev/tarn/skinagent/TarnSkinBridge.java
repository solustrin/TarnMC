package dev.tarn.skinagent;

import java.lang.reflect.Constructor;
import java.lang.reflect.Method;

public final class TarnSkinBridge {
    private TarnSkinBridge() {}

    private static String $tarnNormalizeUuid(String s) {
        if (s == null) return "";
        StringBuilder sb = new StringBuilder(32);
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c != '-') sb.append(Character.toLowerCase(c));
        }
        return sb.toString();
    }

    private static Object $tarnInvokeNoArg(Object obj, String name1, String name2) {
        Class<?> cls = obj.getClass();
        try {
            Method m = cls.getMethod(name1);
            return m.invoke(obj);
        } catch (Throwable ignored) {}
        try {
            Method m = cls.getMethod(name2);
            return m.invoke(obj);
        } catch (Throwable ignored) {}
        return null;
    }

    public static Object $tarnFallbackPackedTextures(Object existing, Object profile) {
        if (existing != null || profile == null) {
            return existing;
        }
        String skinValue = System.getProperty("tarn.skin.value", "");
        if (skinValue == null || skinValue.isEmpty()) {
            return existing;
        }
        try {
            String targetUuid = $tarnNormalizeUuid(System.getProperty("tarn.skin.uuid", ""));
            String targetName = System.getProperty("tarn.skin.name", "");

            Object idObj = $tarnInvokeNoArg(profile, "id", "getId");
            Object nameObj = $tarnInvokeNoArg(profile, "name", "getName");
            String uid = idObj != null ? $tarnNormalizeUuid(idObj.toString()) : "";
            String uname = nameObj != null ? nameObj.toString() : "";

            boolean match = (!targetUuid.isEmpty() && targetUuid.equals(uid))
                || (!targetName.isEmpty() && targetName.equalsIgnoreCase(uname));
            if (!match) {
                return null;
            }

            ClassLoader cl = profile.getClass().getClassLoader();
            Class<?> propClass = Class.forName("com.mojang.authlib.properties.Property", false, cl);
            Constructor<?> ctor = propClass.getConstructor(String.class, String.class, String.class);
            String skinSig = System.getProperty("tarn.skin.signature", "");
            String sig = (skinSig == null || skinSig.isEmpty()) ? null : skinSig;
            return ctor.newInstance("textures", skinValue, sig);
        } catch (Throwable t) {
            return existing;
        }
    }
}
