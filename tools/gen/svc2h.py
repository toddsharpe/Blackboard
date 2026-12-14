"""Turns a vehicle's services, services_svc.yaml, into services.h: where each service's frames go.

A service is a UDP endpoint, or, when its file marks it shared, the name of the shared memory its two ends meet in,
which is named as Control names it: by what the vehicle is built under and the service.
"""

from pathlib import Path


def header(vehicle):
    """services.h: each service, as what a share's init takes for it."""
    services = "".join(
        f'\tinline constexpr char {name}[] = "{vehicle.namespace}.{name}";\n' if vehicle.shared(name)
        else f'\tinline constexpr Udp::endpoint_t {name} = {{ "{service.get("address")}", {service.get("port")} }};\n'
        for name, service in vehicle.services.items()
    )
    return (
        f"#pragma once\n\n//Generated from {vehicle.services_file.name} by {Path(__file__).name}. Do not edit.\n\n"
        f'#include "core/Udp.h"\n\nnamespace Service\n{{\n{services}}}\n'
    )
