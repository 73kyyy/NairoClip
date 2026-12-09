plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val copyEditorFonts = tasks.register<Sync>("copyEditorFonts") {
    from(rootProject.file("../mobile/assets/fonts")) { into("assets/fonts") }
    into(layout.buildDirectory.dir("editor-font-assets"))
}

// Compiles the actual editor UI without the app's FFmpeg/prebuilt-core packaging.
// The test host and its in-memory session never become part of the product APK.
android {
    namespace = "com.nairoclip.editor.qa"
    compileSdk = 34
    defaultConfig {
        applicationId = "com.nairoclip.editor.qa"
        minSdk = 24
        targetSdk = 34
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }
    sourceSets.getByName("main").java.srcDir("../app/src/main/java/com/nairoclip/app/editor")
    sourceSets.getByName("main").assets.srcDir(copyEditorFonts)
    buildFeatures { compose = true }
    composeOptions { kotlinCompilerExtensionVersion = "1.5.14" }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    packaging.resources.excludes += "/META-INF/{AL2.0,LGPL2.1}"
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.06.00"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")
    implementation("androidx.activity:activity-compose:1.8.2")
    implementation("androidx.lifecycle:lifecycle-viewmodel-ktx:2.8.2")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.2")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.8.1")
    androidTestImplementation(platform("androidx.compose:compose-bom:2024.06.00"))
    androidTestImplementation("androidx.compose.ui:ui-test-junit4")
    androidTestImplementation("androidx.test:runner:1.5.2")
    androidTestImplementation("androidx.test.ext:junit:1.1.5")
}

tasks.named("preBuild") { dependsOn(copyEditorFonts) }
