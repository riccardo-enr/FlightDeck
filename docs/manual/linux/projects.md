# Project settings

Put a `flightdeck.toml` in a project folder and start `flightdeck` there. It
opens the window that suits the project:

```toml
name = "I-MPPI"
task = "exploration"   # or "control", the default
vehicle = "uav"        # the only one for now
domain = 42            # used when ROS_DOMAIN_ID is not set

[topics]
map = "/uav/planner/occupied_voxels"
coverage = "/uav/planner/coverage"
```

- **control** shows the reference, tracking error and controller signals.
- **exploration** shows the map found so far, the explored volume and the
  distance flown. The strip at the bottom shows coverage.

`[topics]` renames any [ROS 2 topic](topics.md). `--config` picks another file,
in TOML or JSON.

To change project without closing the window:

```sh
flightdeck --project ~/my_project
```

It switches the open window to the `flightdeck.toml` in that folder, with its
task, topics and domain, or opens a window if there is none. A
`ROS_DOMAIN_ID` set where the command runs wins over the project's `domain`, and
without either it is 0. A window that is recording refuses to switch.

The menu at the top of the sidebar switches back to one of the last 8 projects.
It uses the project's own `domain`, or the window's `ROS_DOMAIN_ID` if the
project has none.

Add it to a project's ROS 2 launch file, and each launch switches the window:

```python
subprocess.Popen(["flightdeck", "--project", "/home/me/my_project"], start_new_session=True,
                 stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
```

- The launch must run on the same computer and as the same user as the window.
- Use `Popen` as above, not `ExecuteProcess`, which would close a window it
  opened when the launch ends.
- With several windows open, the first one switches.
