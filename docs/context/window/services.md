# Services

## What it does
The page "Services" lists the services of systemd, those of the computer and those of the user, and starts, stops, restarts or
continues them. A click opens the details at the side.

## Sources
- `service/systemd_units.cpp`: asks both systemd managers
- `service/systemd_units.h`: `SystemdUnits`, a `Collector` for the topic `services`
- `core/metrics.def#service`: the ids
- `app/service_model.cpp`: filter, search, order, counts
- `app/service_model.h`: `ServiceModel`
- `app/service_actions.cpp`: asks systemd to change a service
- `app/service_actions.h`: `ServiceActions`
- `app/qml/ServicesPage.qml`: the page with its table and menu
- `app/qml/ServicePanel.qml`: the details at the side

## Call stack
```
reading:  Sampler::sample -> SystemdUnits::collect -> every 3 seconds SystemdUnits::request, for "system" and for "user"
             ListUnitsByPatterns "*.service" -> SystemdUnits::received -> one device for each service
             ListUnitFilesByPatterns, once   -> SystemdUnits::receivedFiles -> whether it starts by itself, also for the
                                                                services already listed
          -> Session::devicesChanged -> ServiceModel::update -> ServicesPage.qml
action:   menu or panel -> Main.changeService (asks before stop and restart) -> ServiceActions::run
             -> systemd StartUnit / StopUnit / RestartUnit / ThawUnit, on the session bus or the system bus (password)
             -> signal message -> Notifier::show
```

## Readings
| Id | From | How |
|---|---|---|
| `service.state` | ActiveState, SubState, `cgroup.events` | `stateText()`: frozen = Paused; "active" and "exited" = Finished; auto-restart = Restarting |
| `service.detail` | SubState | systemd's own word |
| `service.description` | Description | |
| `service.memory` | `memory.current` in the service's control group | with the files it keeps in memory. "—" when it does not run |
| `service.startup` | the state of its unit file | `startupOf()`, `startupText()`; not on the page, only `argussweepctl devices services` |

Device ids: `service:system:NAME` and `service:user:NAME`. One more device, `service:status`, says "waiting" until systemd has
answered, or "failed" when neither manager did; `ServiceModel` turns that into `loading` and `unavailable`.

## Rules
- Each heading says under the pointer what its column is.
- Never wait for systemd: a collector returns the last answer and sends the next question.
- Stop and restart are always asked first: the wrong one ends the desktop session.
- A paused service must be continued before it is stopped or restarted. The buttons follow this; the menu shows only the
  entries that fit.
- The menu takes the service's name when it opens: the row under it may change.
- In a narrow window the columns shrink to leave room for the names; "Belongs to" is left out.
- systemd itself asks for the password. The helper has nothing to do with services.

## Where things live
| One | Lives in | Which holds |
|---|---|---|
| action on a service | `kVerbs` in `app/service_actions.cpp` | its name and the method of systemd |
| | `app/qml/ServicesPage.qml` | its entry in the menu |
| | `app/qml/ServicePanel.qml` | its button in the details |
| | `changeService()` in `app/qml/Main.qml` | whether it is asked first |
| word for a state | `stateText()`, `startupText()` in `service/systemd_units.cpp` | systemd's word and ours |
| how often systemd is asked | `kRefreshSeconds` in `service/systemd_units.cpp` | 3 seconds |

## If something is wrong
| What you see | Look at |
|---|---|
| Page stays at loading | `service:status` waits: no answer to `ListUnitsByPatterns` |
| "Could not read services" | both managers failed; `ARGUSSWEEP_LOG=debug` shows why |
| A state is 3 seconds old | normal: `kRefreshSeconds` |
| A running service has no memory value | its control group is in none of the constructor's folders or the slices in them: `groupFolders()` |
| A service is missing | load state "not-found" is left out: only mentioned by another one |

## Tests
`test_models`: `services()`, `servicesWaitForTheFirstResult()`, `startStopAndRestartAskSystemd()`; `app_clicks`:
`stoppingAServiceIsAskedFirst()`; `test_bus`: `everyTopic()`. By hand, every value against `systemctl`: `tests/accuracy.sh`.


Verified: 2b8b88f09460
