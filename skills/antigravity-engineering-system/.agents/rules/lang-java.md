---
trigger: glob
globs: "*.java, pom.xml, build.gradle, build.gradle.kts"
description: "Java idioms. Project conventions win over this list."
---
# Java
- Match the Java version in the build file. Use the wrapper (mvnw or gradlew) when present.
- Keep the project's framework and patterns. Do not swap frameworks.
- try-with-resources for every closeable. Keep equals and hashCode consistent.
- Follow the project's null-handling and exception conventions. Do not swallow exceptions.
- Shared mutable state needs explicit thread-safety reasoning.
