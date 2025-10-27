"""
Copyright (C) Microsoft Corporation. 
Copyright (C) 2025 IAMAI CONSULTING CORP
MIT License.

Demonstrates how to use Project Airsim TestSuite to test various missions.
This uses a  validation module, fault injection module and tests the
hello drone mission through a set of domain randomizations. 
"""

import asyncio

from projectairsim import ProjectAirSimClient, Drone, World
from projectairsim.test import TestBench, SceneRandomizationSpec, EnvProfile
from projectairsim.utils import projectairsim_log
from projectairsim.types import WeatherParameter
from projectairsim.image_utils import ImageDisplay
import validation_module_example, fault_injection_module
from datetime import datetime

if __name__ == "__main__":
    
    # Lists Weather conditions of interest
    weather_of_interest = [
        [WeatherParameter.SNOW, 0.3],
        [WeatherParameter.RAIN, 0.3],
        [WeatherParameter.FOG, 0.3],
        [WeatherParameter.MAPLE_LEAF, 0.3]
    ]

    wind_of_interest = [
        [0, 0, 0],
        [5, 0, 0],
        [0, 5, 0],
        [0, 0, 5],
    ]

    # Initalize SceneGenerationSpec with scenes of interest, currently only one scene can add ,"scene_two_drones.jsonc"
    scene_randomization_spec = SceneRandomizationSpec(
        list_of_scenes=["scene_hello_cesium.jsonc",
                        "scene_hello_cesium2.jsonc"]
    )
    # Add all the desired variations
    scene_randomization_spec.add_weather_variations(weather_of_interest)
    scene_randomization_spec.add_wind_intensity_variation(wind_of_interest)
    scene_randomization_spec.add_cloud_shadow_variation(0.0, 1.0, 0.2)
    # Generate scenario list
    test_cases = scene_randomization_spec.generate_scenario_list()

    # Initialize testsuite with validation module, fault injection module and test cases
    test_bench = TestBench(
        name="Hello Drone Test Bench",  # Name of the test bench
        validation_module=validation_module_example,
        fault_injection_module=fault_injection_module,
        scenarios=test_cases,
    )

    test_bench.save_test_bench("test.csv")
