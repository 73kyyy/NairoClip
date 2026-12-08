"""Run the editor's actual Kotlin state tests without an Android SDK.

Requires Java 17+ on PATH. Downloads pinned Maven artifacts to --cache; this
does not validate Android resources, Compose, JNI packaging or device behavior.
"""
import argparse
from pathlib import Path
import os
import ssl
import subprocess
import urllib.request
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, required=True)
    args = parser.parse_args()
    cache = args.cache.resolve()
    cache.mkdir(parents=True, exist_ok=True)
    repo = Path(__file__).resolve().parents[2]
    artifacts = [
        ("org.jetbrains.kotlin", "kotlin-compiler-embeddable", "1.9.24"),
        ("org.jetbrains.kotlin", "kotlin-stdlib", "1.9.24"),
        ("org.jetbrains.kotlin", "kotlin-script-runtime", "1.9.24"),
        ("org.jetbrains.kotlin", "kotlin-reflect", "1.6.10"),
        ("org.jetbrains.intellij.deps", "trove4j", "1.0.20200330"),
        ("org.jetbrains", "annotations", "13.0"),
        ("org.jetbrains.kotlinx", "kotlinx-coroutines-core-jvm", "1.8.1"),
        ("org.jetbrains.kotlinx", "kotlinx-coroutines-test-jvm", "1.8.1"),
        ("org.json", "json", "20240303"),
        ("junit", "junit", "4.13.2"),
        ("org.hamcrest", "hamcrest-core", "1.3"),
        ("androidx.lifecycle", "lifecycle-viewmodel-android", "2.8.2"),
    ]
    jars = []
    context = ssl.create_default_context()
    for group, name, version in artifacts:
        extension = "aar" if group.startswith("androidx.") else "jar"
        filename = f"{name}-{version}.{extension}"
        target = cache / filename
        base = "https://dl.google.com/dl/android/maven2" if group.startswith("androidx.") else "https://repo.maven.apache.org/maven2"
        url = f"{base}/{group.replace('.', '/')}/{name}/{version}/{filename}"
        if not target.exists():
            print(f"Downloading {filename}", flush=True)
            with urllib.request.urlopen(url, context=context, timeout=90) as response:
                temporary = target.with_suffix(".download")
                with temporary.open("wb") as output:
                    while chunk := response.read(1024 * 1024):
                        output.write(chunk)
                temporary.replace(target)
        if extension == "aar":
            extracted = cache / f"{name}-{version}-classes.jar"
            with zipfile.ZipFile(target) as archive:
                extracted.write_bytes(archive.read("classes.jar"))
            jars.append(extracted)
        else:
            jars.append(target)
    classpath = os.pathsep.join(map(str, jars))
    source = repo / "android/app/src/main/java/com/nairoclip/app/editor"
    test = repo / "android/app/src/test/java/com/nairoclip/app/editor"
    state_files = {"EditorSnapshot.kt", "EditorNavigation.kt", "EditorCommand.kt", "EditorSession.kt",
                   "EditorViewModel.kt", "EditorTools.kt", "EditorTimelineGeometry.kt"}
    sources = sorted(path for path in source.glob("*.kt") if path.name in state_files)
    sources += sorted(test.glob("*.kt"))
    output = cache / "editor-tests.jar"
    subprocess.run(["java", "-Xmx768m", "-cp", classpath,
                    "org.jetbrains.kotlin.cli.jvm.K2JVMCompiler", "-no-stdlib", "-no-reflect",
                    "-jvm-target", "17", "-classpath", classpath, "-d", str(output),
                    *map(str, sources)], check=True, cwd=repo)
    tests = [f"com.nairoclip.app.editor.{path.stem}" for path in sorted(test.glob("*Test.kt"))]
    subprocess.run(["java", "-cp", str(output) + os.pathsep + classpath,
                    "org.junit.runner.JUnitCore", *tests], check=True, cwd=repo)


if __name__ == "__main__":
    main()
