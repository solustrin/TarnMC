package dev.tarn.skinagent;

import moe.yushi.authlibinjector.internal.org.objectweb.asm.ClassReader;
import moe.yushi.authlibinjector.internal.org.objectweb.asm.ClassVisitor;
import moe.yushi.authlibinjector.internal.org.objectweb.asm.ClassWriter;
import moe.yushi.authlibinjector.internal.org.objectweb.asm.MethodVisitor;
import moe.yushi.authlibinjector.internal.org.objectweb.asm.Opcodes;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.lang.instrument.ClassFileTransformer;
import java.lang.instrument.Instrumentation;
import java.security.ProtectionDomain;

public final class TarnSkinAgent {
    private static final String TARGET_MC26 = "com/mojang/authlib/services/MinecraftServicesSessionService";
    private static final String TARGET_LEGACY = "com/mojang/authlib/yggdrasil/YggdrasilMinecraftSessionService";
    private static final String GET_PACKED_DESC = "(Lcom/mojang/authlib/GameProfile;)Lcom/mojang/authlib/properties/Property;";
    private static final String BRIDGE_INTERNAL = "dev/tarn/skinagent/TarnSkinBridge";
    private static final String BRIDGE_RESOURCE = "/" + BRIDGE_INTERNAL + ".class";
    private static final String FALLBACK_METHOD = "$tarnFallbackPackedTextures";
    private static final String FALLBACK_DESC = "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;";

    public static void premain(String agentArgs, Instrumentation inst) {
        byte[] bridgeBytes = loadBridgeBytes();
        if (bridgeBytes == null) {
            System.err.println("[TarnSkinAgent] failed to load bridge bytecode; skin fallback disabled");
            return;
        }
        inst.addTransformer(new Transformer(bridgeBytes), false);
    }

    private static byte[] loadBridgeBytes() {
        try (InputStream in = TarnSkinAgent.class.getResourceAsStream(BRIDGE_RESOURCE)) {
            if (in == null) return null;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) >= 0) {
                if (n > 0) out.write(buf, 0, n);
            }
            return out.toByteArray();
        } catch (Throwable t) {
            System.err.println("[TarnSkinAgent] error reading bridge bytecode: " + t);
            return null;
        }
    }

    static final class Transformer implements ClassFileTransformer {
        private final byte[] bridgeBytes;

        Transformer(byte[] bridgeBytes) {
            this.bridgeBytes = bridgeBytes;
        }

        @Override
        public byte[] transform(
            ClassLoader loader,
            String className,
            Class<?> classBeingRedefined,
            ProtectionDomain protectionDomain,
            byte[] classfileBuffer
        ) {
            if (!TARGET_MC26.equals(className) && !TARGET_LEGACY.equals(className)) {
                return null;
            }
            try {
                ClassReader cr = new ClassReader(classfileBuffer);
                ClassWriter cw = new ClassWriter(cr, ClassWriter.COMPUTE_MAXS);
                SessionVisitor cv = new SessionVisitor(cw, className, bridgeBytes);
                cr.accept(cv, 0);
                if (cv.patched) {
                    System.err.println("[TarnSkinAgent] Hooked offline skin fallback in " + className);
                    return cw.toByteArray();
                }
                return null;
            } catch (Throwable t) {
                System.err.println("[TarnSkinAgent] transform error on " + className + ": " + t);
                return null;
            }
        }
    }

    static final class SessionVisitor extends ClassVisitor {
        private final String targetClassName;
        private final byte[] bridgeBytes;
        boolean patched = false;

        SessionVisitor(ClassVisitor cv, String targetClassName, byte[] bridgeBytes) {
            super(Opcodes.ASM9, cv);
            this.targetClassName = targetClassName;
            this.bridgeBytes = bridgeBytes;
        }

        @Override
        public MethodVisitor visitMethod(int access, String name, String descriptor, String signature, String[] exceptions) {
            MethodVisitor mv = super.visitMethod(access, name, descriptor, signature, exceptions);
            if ("getPackedTextures".equals(name) && GET_PACKED_DESC.equals(descriptor) && mv != null) {
                patched = true;
                return new ReturnHookVisitor(mv, targetClassName);
            }
            return mv;
        }

        @Override
        public void visitEnd() {
            if (patched && bridgeBytes != null) {
                // Inject helper methods directly into the target session service class so
                // isolated mod-loader classloaders (Fabric Knot, NeoForge, etc.) never need
                // to resolve any external dev.tarn.skinagent.* class at runtime.
                ClassReader bridgeReader = new ClassReader(bridgeBytes);
                bridgeReader.accept(new MethodCopyVisitor(cv, targetClassName), ClassReader.SKIP_DEBUG);
            }
            super.visitEnd();
        }
    }

    static final class ReturnHookVisitor extends MethodVisitor {
        private final String targetClassName;

        ReturnHookVisitor(MethodVisitor mv, String targetClassName) {
            super(Opcodes.ASM9, mv);
            this.targetClassName = targetClassName;
        }

        @Override
        public void visitInsn(int opcode) {
            if (opcode == Opcodes.ARETURN) {
                // Stack top: Property (may be null)
                // Push arg1 (GameProfile), invoke injected static fallback on this class, cast back to Property
                super.visitVarInsn(Opcodes.ALOAD, 1);
                super.visitMethodInsn(
                    Opcodes.INVOKESTATIC,
                    targetClassName,
                    FALLBACK_METHOD,
                    FALLBACK_DESC,
                    false
                );
                super.visitTypeInsn(Opcodes.CHECKCAST, "com/mojang/authlib/properties/Property");
            }
            super.visitInsn(opcode);
        }
    }

    static final class MethodCopyVisitor extends ClassVisitor {
        private final ClassVisitor target;
        private final String targetClassName;

        MethodCopyVisitor(ClassVisitor target, String targetClassName) {
            super(Opcodes.ASM9);
            this.target = target;
            this.targetClassName = targetClassName;
        }

        @Override
        public MethodVisitor visitMethod(int access, String name, String descriptor, String signature, String[] exceptions) {
            if ((access & Opcodes.ACC_STATIC) == 0 || "<init>".equals(name) || "<clinit>".equals(name)) {
                return null;
            }
            int newAccess = (access & ~(Opcodes.ACC_PUBLIC | Opcodes.ACC_PROTECTED))
                | Opcodes.ACC_PRIVATE | Opcodes.ACC_SYNTHETIC;
            MethodVisitor mv = target.visitMethod(newAccess, name, descriptor, signature, exceptions);
            if (mv == null) return null;
            return new MethodVisitor(Opcodes.ASM9, mv) {
                @Override
                public void visitMethodInsn(int opcode, String owner, String mName, String mDesc, boolean isInterface) {
                    if (BRIDGE_INTERNAL.equals(owner)) {
                        owner = targetClassName;
                    }
                    super.visitMethodInsn(opcode, owner, mName, mDesc, isInterface);
                }
            };
        }
    }
}
