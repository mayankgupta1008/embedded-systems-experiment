FROM python:3.12-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
        git \
        ca-certificates \
        srecord \
    && rm -rf /var/lib/apt/lists/*

# Pinned - PyPI se verify kiye hue (Aug 2026)
# esptool 4.x jaan-boojh ke, kyunki 5.x mein CLI syntax badla hai
RUN pip install --no-cache-dir platformio==6.1.19 esptool==4.8.1

ENV PLATFORMIO_CORE_DIR=/pio

# ponytail: root as-is. Repo :ro mount hai aur build output volume mein
# jata hai, isliye host pe koi file nahi likhi jati - uid match karne ki
# zaroorat hi nahi.
WORKDIR /project

# Container zinda rahega - build 'exec' se honge, 'run' se nahi
CMD ["sleep", "infinity"]
