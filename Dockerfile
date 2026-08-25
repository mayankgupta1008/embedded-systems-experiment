FROM python:3.12-slim

ARG USER_ID=1000
ARG GROUP_ID=1000

RUN apt-get update && apt-get install -y --no-install-recommends \
        git \
        ca-certificates \
        srecord \
    && rm -rf /var/lib/apt/lists/*

# Pinned - PyPI se verify kiye hue (Aug 2026)
# esptool 4.x jaan-boojh ke, kyunki 5.x mein CLI syntax badla hai
RUN pip install --no-cache-dir platformio==6.1.19 esptool==4.8.1

ENV PLATFORMIO_CORE_DIR=/pio

RUN groupadd -g ${GROUP_ID} dev 2>/dev/null || true \
    && useradd -m -u ${USER_ID} -g ${GROUP_ID} dev 2>/dev/null || true \
    && mkdir -p /pio && chown -R ${USER_ID}:${GROUP_ID} /pio

USER ${USER_ID}:${GROUP_ID}
WORKDIR /project

# Container zinda rahega - build 'exec' se honge, 'run' se nahi
CMD ["sleep", "infinity"]
