// 3dnewland's Android app (README.md, Releases):
//   native/android> gradlew assembleRelease -Pnl.sdl2=<SDL2 source> -Pnl.zstd=<zstd source> -Pnl.png=<libpng source>
// The program (native/CMakeLists.txt) is libmain.so, run by SDL's activity (NlActivity), with libSDL2.so and
// libshaderc_shared.so (the vertex shader compiler, from the NDK's own shaderc: buildShaderc below). Nothing of
// the game is in it: the app makes the native code from the player's dump, with the build tools that
// tools/package/android_tools.sh <folder> makes: -Pnl.tools=<folder>. Without them it takes only native code
// that a PC built (Build for Android in 3dnewland's launcher there).
plugins {
    id("com.android.application")
}

// 3dnewland's version, as the PC builds have it (native/CMakeLists.txt)
val nlVersion: String = Regex("""set\(NL_NATIVE_VERSION "([^"]+)"\)""")
    .find(rootProject.file("../CMakeLists.txt").readText())?.groupValues?.get(1) ?: error("no NL_NATIVE_VERSION")
val nlVersionCode: Int = nlVersion.split(".").map { it.toIntOrNull() ?: 0 }.let {
    it.getOrElse(0) { 0 } * 10000 + it.getOrElse(1) { 0 } * 100 + it.getOrElse(2) { 0 }
}

fun nlPath(name: String): String {
    val env = "NL_" + name.uppercase()
    val value = (project.findProperty("nl.$name") as String?) ?: System.getenv(env)
        ?: error("nl.$name is needed: -Pnl.$name=<folder> (or $env)")
    return file(value).absolutePath.replace('\\', '/')
}
val sdlSource = nlPath("sdl2")
val tools: String? = ((project.findProperty("nl.tools") as String?) ?: System.getenv("NL_TOOLS"))?.let { file(it).absolutePath.replace('\\', '/') }
if (tools != null && file("$tools/version.txt").readText().trim() != nlVersion) error("$tools is another version's: run tools/package/android_tools.sh again")
val jobs = (project.findProperty("nl.jobs") as String?) ?: "8"   // this PC resets under all-core builds

android {
    namespace = "io.github.gminustwo.newland"
    compileSdk = 35
    ndkVersion = "27.3.13750724"

    defaultConfig {
        applicationId = "io.github.gminustwo.newland"
        minSdk = 29
        targetSdk = 35
        versionCode = nlVersionCode
        versionName = nlVersion
        ndk {
            abiFilters += listOf("arm64-v8a")   // the native code is built for it (build_module.py --target android-arm64)
        }
        externalNativeBuild {
            cmake {
                arguments(
                    "-DNL_ANDROID_TOOLS=${tools ?: ""}",
                    "-DNL_SDL2_SOURCE=$sdlSource",
                    "-DNL_ZSTD_SOURCE=${nlPath("zstd")}",
                    "-DNL_PNG_SOURCE=${nlPath("png")}",
                    "-DANDROID_STL=c++_static",
                    "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON",   // 16 KB pages (Android 15)
                    "-DCMAKE_JOB_POOLS=nl=$jobs",
                    "-DCMAKE_JOB_POOL_COMPILE=nl",
                    "-DCMAKE_JOB_POOL_LINK=nl",
                )
                // the program, and libadrenotools' loader and hooks (a GPU driver the player installed: native/CMakeLists.txt)
                targets("3dnewland", "nl_adrenotools", "nl_hook_impl", "nl_main_hook")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.31.6"
        }
    }

    sourceSets {
        named("main") {
            java.srcDirs("src/main/java", "$sdlSource/android-project/app/src/main/java")   // SDL's Java side
            assets.srcDir(layout.buildDirectory.dir("generated/sysdata-assets"))   // sysdata/ (below)
            tools?.let { jniLibs.srcDir("$it/lib") }
        }
    }

    // NL_ANDROID_KEYSTORE (+ _PASS, _ALIAS): the release key; without it the debug key
    val keystore = System.getenv("NL_ANDROID_KEYSTORE")
    signingConfigs {
        if (keystore != null) {
            create("release") {
                storeFile = file(keystore)
                storePassword = System.getenv("NL_ANDROID_KEYSTORE_PASS")
                keyAlias = System.getenv("NL_ANDROID_KEY_ALIAS") ?: "3dnewland"
                keyPassword = System.getenv("NL_ANDROID_KEYSTORE_PASS")
            }
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release") ?: signingConfigs.getByName("debug")
        }
    }

    // The native libraries unpacked into the app's native library folder when it is installed: libadrenotools loads its
    // hooks from there by name (a GPU driver the player installed), which it cannot do inside the APK. The build tools are
    // programs, which Android runs only from there.
    packaging {
        jniLibs.useLegacyPackaging = true
        jniLibs.keepDebugSymbols += listOf("**/libnl_build_files.so", "**/libnl_zig.so")   // (a zip; and one without symbols)
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// shaderc as the NDK has it (../shaderc/Android.mk): libshaderc_shared.so beside libmain.so, which runtime/pica_vsgen.c
// loads to compile the game's vertex shaders. Without it they ran on the GPU's interpreter, a few frames a second on a
// phone (#37). Built into build/shaderc (a minute or two the first time), again when the NDK or the makefiles change.
val shadercOut = layout.buildDirectory.dir("shaderc").get().asFile
val buildShaderc = tasks.register<Exec>("buildShaderc") {
    val ndk = androidComponents.sdkComponents.ndkDirectory
    val makefiles = file("../shaderc")
    inputs.dir(makefiles)
    inputs.property("ndk", android.ndkVersion)
    outputs.dir(File(shadercOut, "libs"))
    doFirst {
        val windows = System.getProperty("os.name").startsWith("Windows")
        commandLine(
            ndk.get().file(if (windows) "ndk-build.cmd" else "ndk-build").asFile.absolutePath,
            "NDK_PROJECT_PATH=null",
            "APP_BUILD_SCRIPT=" + File(makefiles, "Android.mk").absolutePath,
            "NDK_APPLICATION_MK=" + File(makefiles, "Application.mk").absolutePath,
            "NDK_OUT=" + File(shadercOut, "obj").absolutePath,
            "NDK_LIBS_OUT=" + File(shadercOut, "libs").absolutePath,
            "-j$jobs",
        )
    }
}
android.sourceSets.named("main") { jniLibs.srcDir(File(shadercOut, "libs")) }
tasks.named("preBuild") { dependsOn(buildShaderc) }

// 3dnewland-<version>-android-arm64.apk, as the release names it
android.applicationVariants.configureEach {
    outputs.configureEach {
        (this as com.android.build.gradle.internal.api.BaseVariantOutputImpl).outputFileName =
            "3dnewland-$nlVersion-android-arm64${if (buildType.name == "release") "" else "-" + buildType.name}.apk"
    }
}

// The open-source 3DS system archives (externals/open_source_archives: the Mii data, the bad word list, the font) as the
// APK's assets/sysdata/: the game unpacks them into its user/sysdata/ at its start (native/runtime/sysdata.c)
val sysdataAssets = tasks.register<Copy>("sysdataAssets") {
    from("../../../externals/open_source_archives") { include("*.romfs", "README.md", "OFL-Montserrat.txt") }
    into(layout.buildDirectory.dir("generated/sysdata-assets/sysdata"))
}
tasks.named("preBuild") { dependsOn(sysdataAssets) }

// The build tools' licenses as the APK's assets/licenses/
val licenseAssets = tasks.register<Sync>("licenseAssets") {
    tools?.let { from("$it/licenses") }
    into(layout.buildDirectory.dir("generated/sysdata-assets/licenses"))
}
tasks.named("preBuild") { dependsOn(licenseAssets) }
