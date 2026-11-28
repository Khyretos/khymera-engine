---
id: animation/car-driver-sits-on-the-cushion
title: A car's driver sits on the left front cushion, not on top of the seats
area: animation
kind: fix
status: merged
date: 2026-11-28
tasks: [158]
tags: [vehicle, car, rider, seat, driver, synty, steering wheel]
what: In a Synty car the rider sat half out of the roof, in the middle of the car.
why: "Kees 2026-11-28: the motorbike and cars are editable, but the first guess should be close."
how: "Synty puts all seats in one part (Seats_01) with the backrests; its top middle is the backrests' top between the seats. For cars: take the seat vertices left of the middle in the front 0.8 m, sit at that row's middle at the top of its front half (the cushion). A part named steering (Synty: SteeringW) is the wheel the hands hold."
purpose: Any car model made into a vehicle; the seat shape in Interactions moves it from there.
settings: []
proof: []
---

## What happened

`splitVehicleModel` used a seat part's top as the hips, right for a bike's
saddle and wrong for a car's seats.

## The fix

`engine/src/VehicleModel.cpp` (`driverSeat`); test
`VehicleModel.ACarsDriverSitsOnTheLeftFrontCushion`.
