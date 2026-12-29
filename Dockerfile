# LumiLang in Docker (AGENTS.md). The default image draws a design into a PNG and checks it; `--target dev` holds the
# compiler and the whole repository, to change the engine and run its tests. Base images are pinned by digest, the fetched
# sources by host/deps/*.json and lumilang/engine/deps/*.json, the npm packages by their lock files. @req CI-69

FROM node:22-trixie@sha256:797b650165d4bcb42a5b09cf1322cd75269a46d9aa4c7dcfae4442f30b0380ea AS build
ENV HOME=/tmp FETCHDEP_CACHE=/opt/fetchdep npm_config_audit=false npm_config_fund=false npm_config_update_notifier=false
RUN install -d -o node -g node /lumilang /opt/fetchdep
USER node
WORKDIR /lumilang
# The pinned sources first: an edited engine file does not fetch them again.
COPY --chown=node:node tools/fetchdep.py tools/
COPY --chown=node:node host/deps host/deps
COPY --chown=node:node lumilang/engine/deps lumilang/engine/deps
RUN for pin in host/deps/*.json lumilang/engine/deps/*.json; do python3 tools/fetchdep.py "$pin" || exit 1; done
COPY --chown=node:node . .
RUN test -f lumilang-tools/package.json || { echo "The folder lumilang-tools is empty. Run this, then build again: git submodule update --init" >&2; exit 1; }
RUN npm ci --prefix lumilang-tools --omit=dev && python3 lumilang/render_harness/build.py
# What the default image takes, without debug symbols.
RUN mkdir /tmp/image && cp --parents -r docker/lumilang LICENSE NOTICE licenses lumilang/lib lumilang/theme.json lumilang/render_harness/build/render_harness \
      host/build/liblvgl_host.so lumilang-tools/LICENSE lumilang-tools/node_modules lumilang-tools/packages/lumilangcheck /tmp/image \
    && strip /tmp/image/lumilang/render_harness/build/render_harness /tmp/image/host/build/liblvgl_host.so

FROM build AS dev
USER root
# The checker's packages where a mounted tree, which has none, finds them too.
RUN cp -r /tmp/image/lumilang-tools/node_modules /node_modules
# gdb and lizard, which one test each needs; Debian's packages as they were on the base image's day.
RUN sed -i -E 's#http://deb.debian.org/(debian|debian-security)/?$#http://snapshot.debian.org/archive/\1/20261219T000000Z#' /etc/apt/sources.list.d/debian.sources \
    && apt-get -o Acquire::Check-Valid-Until=false -o Acquire::Retries=5 update -qq \
    && apt-get install -y -qq --no-install-recommends gdb python3-pip > /dev/null && rm -rf /var/lib/apt/lists/* \
    && python3 -m pip install -q --no-cache-dir --break-system-packages --root-user-action=ignore --require-hashes -r docker/lizard.txt
USER node
# Every package into npm's cache, so that `npm ci` in a mounted tree needs no network. Any user may run the image
# (`docker run -u`), so that cache and the fetched sources are everyone's to write.
RUN npm ci --prefix lumilang-tools && npm ci && chmod -R a+rwX /opt/fetchdep /tmp/.npm
ENV PATH=/lumilang/docker:$PATH npm_config_prefer_offline=true
CMD ["bash"]

FROM node:22-trixie-slim@sha256:45721e27b64d8e502e2f73c1662ecc4ec1e21da6c750402cbff7b508b4e42298
COPY --from=build /tmp/image /lumilang
ENV PATH=/lumilang/docker:$PATH
USER node
WORKDIR /work
ENTRYPOINT ["lumilang"]
CMD ["help"]
