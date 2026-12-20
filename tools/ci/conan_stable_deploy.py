# SPDX-License-Identifier: GPL-2.0-or-later
"""Conan deployer giving the CI-built Debug packages fixed folders.

The Windows test workflow rebuilds Boost, oneTBB and SDL_image. Conan stores a
package it builds under a random folder, and `conan cache restore` moves it to a
folder named after the package revision, which changes on every rebuild. Their
headers then preprocess with a different path, so sccache misses every
translation unit that includes them. Deploying these packages to a path that
depends only on their name keeps compiler-cache keys stable across rebuilds,
archives and branches.

Usage: conan install ... --deployer=tools/ci/conan_stable_deploy.py
"""

import os
import shutil

# Matches the --build=missing patterns of .github/workflows/new-horizons-windows-tests.yml.
STABLE_PACKAGES = ('boost', 'onetbb', 'sdl_image')


def deploy(graph, output_folder, **kwargs):
    conanfile = graph.root.conanfile
    root = os.path.join(output_folder, 'nh-stable-deps')
    for dependency in conanfile.dependencies.values():
        if dependency.package_folder is None or dependency.ref.name not in STABLE_PACKAGES:
            continue
        folder = os.path.join(root, dependency.context, dependency.ref.name)
        if os.path.isdir(folder):
            shutil.rmtree(folder)
        shutil.copytree(dependency.package_folder, folder, symlinks=True)
        dependency.set_deploy_folder(folder)
        conanfile.output.info(f'Deployed {dependency.ref} to {folder}')
