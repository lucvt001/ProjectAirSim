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


async def test_using_test_suite():
    # Create a Project AirSim client
    client = ProjectAirSimClient()
    # Initialize an ImageDisplay object to display camera sub-windows
    try:
        new_bench = TestBench.load_test_bench_from_file(
            "mission_test.csv", f"testbench-{datetime.now().strftime('%Y-%m-%d')}"
        )

        # Connect to simulation environment
        client.connect()
        # Run the test bench
        await new_bench.test_and_validate_scenarios(client, mission_script, "Drone1")

    except Exception as err:
        projectairsim_log().error(f"Exception occurred: {err}", exc_info=True)

    finally:
        # Always disconnect from the simulation environment to allow next connection
        client.disconnect()


async def mission_script(drone: Drone, world: World, client: ProjectAirSimClient):

    # ------------------------------------------------------------------------------

    # Set the drone to be ready to fly
    drone.enable_api_control()
    drone.arm()

    # ------------------------------------------------------------------------------

    projectairsim_log().info("takeoff_async: starting")
    takeoff_task = (
        await drone.takeoff_async()
    )  # schedule an async task to start the command

    # Example 1: Wait on the result of async operation using 'await' keyword
    await takeoff_task
    projectairsim_log().info("takeoff_async: completed")

    # ------------------------------------------------------------------------------

    # Command the drone to move up in NED coordinate system at 1 m/s for 4 seconds
    move_up_task = await drone.move_by_velocity_async(
        v_north=0.0, v_east=0.0, v_down=-3.0, duration=6.0
    )
    projectairsim_log().info("Move-Up invoked")

    await move_up_task
    projectairsim_log().info("Move-Up completed")

    # ------------------------------------------------------------------------------

    # Command the Drone to move down in NED coordinate system at 1 m/s for 4 seconds
    move_down_task = await drone.move_by_velocity_async(
        v_north=0.0, v_east=0.0, v_down=3.0, duration=7.0
    )  # schedule an async task to start the command
    projectairsim_log().info("Move-Down invoked")

    # Example 2: Wait for move_down_task to complete before continuing
    while not move_down_task.done():
        await asyncio.sleep(0.005)
    projectairsim_log().info("Move-Down completed")

    # ------------------------------------------------------------------------------

    # projectairsim_log().info("land_async: starting")
    # land_task = await drone.land_async()
    # await land_task
    # projectairsim_log().info("land_async: completed")

    # ------------------------------------------------------------------------------

    # Shut down the drone
    # drone.disarm()
    drone.disable_api_control()

    return


if __name__ == "__main__":
    asyncio.run(test_using_test_suite())
