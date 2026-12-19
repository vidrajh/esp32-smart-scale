"""Create local scale settings once without printing or overwriting credentials."""

from pathlib import Path
import secrets


def main():
    include = Path(__file__).resolve().parents[1] / "include"
    target = include / "local_config.h"
    template = (include / "local_config.example.h").read_text(encoding="utf-8")
    config = template.replace('AP_PASS[] = "";', f'AP_PASS[] = "{secrets.token_urlsafe(18)}";')
    try:
        with target.open("x", encoding="utf-8") as output:
            output.write(config)
    except FileExistsError:
        print("Keeping existing include/local_config.h")
    else:
        print("Created include/local_config.h with a unique setup password.")


if __name__ == "__main__":
    main()
