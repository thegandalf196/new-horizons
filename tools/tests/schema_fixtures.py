# SPDX-License-Identifier: GPL-2.0-or-later
"""Resolve only the explicitly selected local Draft 4 dependencies."""
from jsonschema import Draft4Validator
from referencing import Registry, Resource
from referencing.jsonschema import DRAFT4


def local_validator(load, name, *dependencies):
    registry = Registry().with_resources(
        (filename, Resource.from_contents(load('config/schemas/' + filename),
                                          default_specification=DRAFT4))
        for filename in dependencies
    )
    return Draft4Validator(load('config/schemas/' + name), registry=registry)


def hero_validator(load):
    return local_validator(load, 'newHorizonsHeroes.json', 'newHorizonsPerks.json')
