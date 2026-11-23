# Box2D ray cast A/B (task 102b)

Casts 1000 rays at 400 static crates and balls (the same geometry in every
Box2D version, so the answers match: the program prints their sum) and prints
the best time of 200 repeats. Built against two Box2D versions it shows what a
new version does to ray casts with nothing of ours in between.

    git clone --depth 1 --branch v3.1.1 https://github.com/erincatto/box2d.git b2-old
    # the engine's version: build/_deps/box2d-src (CMakeLists.txt, GIT_TAG)
    for src in b2-old build/_deps/box2d-src; do
      cmake -S $src -B /tmp/ab-$(basename $src) -DCMAKE_BUILD_TYPE=Release -DBOX2D_SAMPLES=OFF \
            -DBOX2D_UNIT_TESTS=OFF -DBOX2D_DOCS=OFF -DBUILD_SHARED_LIBS=OFF -DBOX2D_VALIDATE=OFF \
            -DBOX2D_PROFILE=OFF -DBOX2D_BENCHMARKS=OFF
      make -C /tmp/ab-$(basename $src) -j8 box2d
      gcc -O3 -march=native -I$src/include tools/benchmarks/box2d_ray_ab/ray_ab.c \
          /tmp/ab-$(basename $src)/src/libbox2d.a -lm -lpthread -o /tmp/ray-$(basename $src)
    done
    /tmp/ray-b2-old; /tmp/ray-box2d-src

The result and what it means: docs/OPTIMIZATION.md entry 73.
