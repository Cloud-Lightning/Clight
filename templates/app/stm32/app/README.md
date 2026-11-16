# STM32 App Entry

Add this app folder to your STM32 build include/source list, then call the C
wrapper from CubeMX USER CODE:

```c
#include "ClightAppEntry.h"

/* USER CODE BEGIN 2 */
ClightAppMain();
/* USER CODE END 2 */
```

Keep CubeMX generated files in the STM32 project. Clight remains a separate
framework directory.
