# Clight App Templates

These templates create the project-owned entry layer that calls into application
code while keeping Clight as a framework-only directory.

Use the command-line helper from a project root:

```powershell
python Clight\tools\clight_app_init.py --platform esp32
python Clight\tools\clight_app_init.py --platform hpm
python Clight\tools\clight_app_init.py --platform stm32
```

The generator does not overwrite existing files unless `--force` is passed.
