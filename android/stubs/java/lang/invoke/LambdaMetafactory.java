// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// So para o javac: o android.jar nao declara o metafactory que as lambdas citam. Nao entra no APK (o d8
// reescreve as lambdas). E o papel do core-lambda-stubs.jar do SDK, que o Termux nao tem.
package java.lang.invoke;

public class LambdaMetafactory {
    public static CallSite metafactory(MethodHandles.Lookup caller, String name, MethodType type,
            MethodType samType, MethodHandle impl, MethodType instantiated) {
        return null;
    }

    public static CallSite altMetafactory(MethodHandles.Lookup caller, String name, MethodType type, Object... args) {
        return null;
    }
}
