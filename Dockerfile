# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

FROM --platform=linux/amd64 debian:bookworm-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl make python3 xz-utils \
 && rm -rf /var/lib/apt/lists/*

ARG ATFE_URL=https://artifacts.tools.arm.com/llvm-embedded/23.1.0/ATfE-23.1.0-Linux-x86_64.tar.xz
ARG ATFE_SHA256=a7be511613af15151c93961ad39c8cf9ae6889a453c8b547f42f4051a416dc8e

RUN curl -fsSL -o /tmp/atfe.tar.xz "$ATFE_URL" \
 && echo "$ATFE_SHA256  /tmp/atfe.tar.xz" | sha256sum -c - \
 && mkdir -p /opt/atfe \
 && tar -xJf /tmp/atfe.tar.xz -C /opt/atfe --strip-components=1 \
 && rm -rf /tmp/atfe.tar.xz /opt/atfe/docs /opt/atfe/samples \
 && /opt/atfe/bin/clang --version

ENV PATH=/opt/atfe/bin:$PATH \
    HOME=/tmp

WORKDIR /work/firmware
CMD ["bash"]
