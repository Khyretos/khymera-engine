# engine.kreative-kompas.com: the showcase (Hugo, docs/website/) and the manual
# (docs/ as a book, tools/docs_site/book.py, at /docs/) in one small nginx image. Build from the
# repository root (docs/website/docker-compose.yml does):
#   docker build -f docs/website/Dockerfile -t kke-website .

# --- The showcase site (Hugo extended, pinned) ---
FROM debian:trixie-slim AS site
# renovate: datasource=github-releases depName=gohugoio/hugo extractVersion=^v(?<version>.+)$
ARG HUGO_VERSION=0.169.0
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends ca-certificates curl >/dev/null \
 && curl -fsSL "https://github.com/gohugoio/hugo/releases/download/v${HUGO_VERSION}/hugo_extended_${HUGO_VERSION}_linux-amd64.tar.gz" \
    | tar -xz -C /usr/local/bin hugo \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY docs/website/ ./
ARG SITE_URL=https://engine.kreative-kompas.com/
RUN hugo --minify --gc --baseURL "${SITE_URL}" -d /out

# --- The manual (the same book as the editor's Help > Manual, served at /docs/) ---
# tools/docs_site/book.py, standard library only: no packages to install.
FROM python:3.14-slim AS docs
WORKDIR /src
COPY tools/docs_site/ tools/docs_site/
COPY docs/ docs/
# The Lua API reference comes from engine/api, the C++ reference from the public headers.
COPY engine/api/ engine/api/
COPY engine/include/ engine/include/
# The demo pages come from games/<demo>/README.md and demos/<demo>/README.md, and llms-full.txt quotes
# AGENTS.md, the skills and files under games/.
COPY games/ games/
COPY demos/ demos/
COPY AGENTS.md ./
COPY assets/branding/generated/app-128.png assets/branding/generated/app-128.png
COPY assets/branding/khymera/ assets/branding/khymera/
COPY assets/fonts/Saira-Variable.ttf assets/fonts/SairaCondensed-Bold.ttf assets/fonts/SairaCondensed-BlackItalic.ttf assets/fonts/Saira-OFL.txt assets/fonts/Inter-Regular.ttf assets/fonts/Inter-SemiBold.ttf assets/fonts/NotoSans-Regular.ttf assets/fonts/NotoSans-Bold.ttf assets/fonts/NotoSans-Italic.ttf assets/fonts/FiraCode-Regular.ttf assets/fonts/
ARG SITE_URL=https://engine.kreative-kompas.com/
RUN python3 tools/docs_site/book.py /out/docs --strict --public --site-url "${SITE_URL}docs"

# --- Serve (unprivileged nginx on port 8080) ---
FROM nginxinc/nginx-unprivileged:1.30-alpine
COPY docs/website/nginx.conf /etc/nginx/conf.d/default.conf
COPY --from=site /out /usr/share/nginx/html
COPY --from=docs /out/docs /usr/share/nginx/html/docs
EXPOSE 8080
HEALTHCHECK --interval=30s --timeout=3s CMD wget -qO /dev/null http://127.0.0.1:8080/ || exit 1
