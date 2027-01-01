// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
model MotorRig "Current control of a small motor with a propeller on an Arduino Uno"
  PaperboatHardware.ArduinoUnoR3 uno "The board: its pins are what a flow reads and writes"
    annotation(Placement(transformation(extent = {{-250, -40}, {-170, 40}})));
  Modelica.Electrical.Analog.Basic.Potentiometer potentiometer(R = 10000, useRinput = true) "10 kOhm between 5 V and ground, wiper on A0"
    annotation(Placement(transformation(extent = {{-270, -140}, {-250, -120}})));
  Modelica.Blocks.Math.Gain perDegree(k = 1/270) "Its 270 degrees of travel"
    annotation(Placement(transformation(extent = {{-310, -210}, {-290, -190}})));
  Modelica.Electrical.Analog.Ideal.ControlledIdealTwoWaySwitch legD9(level = 2.5) "D9 high: the motor's first lead to 12 V, low: to ground"
    annotation(Placement(transformation(origin = {20, 75}, extent = {{-10, -10}, {10, 10}}, rotation = 90)));
  Modelica.Electrical.Analog.Ideal.ControlledIdealTwoWaySwitch legD10(level = 2.5) "The same for D10 and the second lead"
    annotation(Placement(transformation(origin = {170, 75}, extent = {{-10, 10}, {10, -10}}, rotation = 90)));
  Modelica.Electrical.Analog.Sources.ConstantVoltage supply(V = 12) "The motor's supply"
    annotation(Placement(transformation(extent = {{85, 140}, {105, 160}})));
  Modelica.Electrical.Analog.Sensors.CurrentSensor currentSensor "In series with the motor"
    annotation(Placement(transformation(extent = {{40, 15}, {60, 35}})));
  Modelica.Electrical.Analog.Basic.Resistor winding(R = 8.77) "The winding's resistance"
    annotation(Placement(transformation(extent = {{120, 15}, {140, 35}})));
  Modelica.Electrical.Analog.Basic.RotationalEMF motor(k = 0.0146) "14.6 mN.m/A"
    annotation(Placement(transformation(extent = {{160, 35}, {180, 15}})));
  Modelica.Mechanics.Rotational.Components.Inertia rotor(J = 2.7e-7, phi(start = 0, fixed = true), w(start = 0, fixed = true)) "The motor's rotor, at rest"
    annotation(Placement(transformation(extent = {{220, 15}, {240, 35}})));
  Modelica.Mechanics.Rotational.Components.Damper friction(d = 2.4e-7) "The motor's own friction, 0.2 mN.m at no-load speed"
    annotation(Placement(transformation(extent = {{260, -32}, {280, -12}})));
  Modelica.Mechanics.Rotational.Components.Fixed case_ "The motor's case"
    annotation(Placement(transformation(extent = {{350, -80}, {370, -60}})));
  Modelica.Mechanics.Rotational.Components.Inertia propeller(J = 2.4e-5) "The propeller: 7 g, 203 mm"
    annotation(Placement(transformation(extent = {{300, 15}, {320, 35}})));
  Modelica.Mechanics.Rotational.Sources.QuadraticSpeedDependentTorque air(tau_nominal = -0.0070, w_nominal = 314.159, TorqueDirection = false) "The propeller's drag: 7 mN.m at 3000 rpm"
    annotation(Placement(transformation(extent = {{420, 15}, {400, 35}})));
  Modelica.Blocks.Math.Gain against(k = -1) "A load pushes against the positive direction"
    annotation(Placement(transformation(extent = {{250, 65}, {270, 85}})));
  Modelica.Mechanics.Rotational.Sources.Torque push "A finger or a gust on the propeller"
    annotation(Placement(transformation(extent = {{330, 65}, {350, 85}})));
  Modelica.Mechanics.Rotational.Sensors.SpeedSensor speedSensor "The propeller's speed"
    annotation(Placement(transformation(extent = {{350, -30}, {370, -10}})));
  Modelica.Blocks.Continuous.FirstOrder currentFilter(T = 0.01, initType = Modelica.Blocks.Types.Init.InitialOutput, y_start = 0) "The current as the sensor's filter shows it"
    annotation(Placement(transformation(extent = {{350, -130}, {370, -110}})));
  Modelica.Blocks.Math.Gain perAmpere(k(unit = "V/A") = 5) "The current sensor's scale"
    annotation(Placement(transformation(extent = {{30, -100}, {10, -80}})));
  Modelica.Electrical.Analog.Sources.SignalVoltage sensorOut "2.5 V is no current"
    annotation(Placement(transformation(origin = {-40, -120}, extent = {{-10, -10}, {10, 10}}, rotation = 270)));
  Modelica.Electrical.Analog.Sources.ConstantVoltage middle(V = 2.5) "The voltage the sensor puts out at no current"
    annotation(Placement(transformation(extent = {{0, -180}, {20, -160}})));
  Modelica.Electrical.Analog.Basic.Resistor filterR(R = 1000) "With the capacitor, 10 ms"
    annotation(Placement(transformation(extent = {{-80, -110}, {-100, -90}})));
  Modelica.Electrical.Analog.Basic.Capacitor filterC(C = 10e-6, v(start = 2.5, fixed = true))
    annotation(Placement(transformation(extent = {{-100, -170}, {-80, -150}})));
  Modelica.Electrical.Analog.Basic.Ground groundBoard
    annotation(Placement(transformation(extent = {{-350, -40}, {-330, -20}})));
  Modelica.Electrical.Analog.Basic.Ground groundPot
    annotation(Placement(transformation(extent = {{-190, -160}, {-170, -140}})));
  Modelica.Electrical.Analog.Basic.Ground groundSupply
    annotation(Placement(transformation(extent = {{140, 120}, {160, 140}})));
  Modelica.Electrical.Analog.Basic.Ground groundFilter
    annotation(Placement(transformation(extent = {{-60, -200}, {-40, -180}})));
  Modelica.Electrical.Analog.Basic.Ground groundSensor
    annotation(Placement(transformation(extent = {{38, -220}, {58, -200}})));
  Modelica.Blocks.Interfaces.RealInput angle(unit = "deg") "Potentiometer's angle, 0 to 270; 135 asks no current"
    annotation(Placement(transformation(extent = {{-374, -214}, {-346, -186}})));
  Modelica.Blocks.Interfaces.RealInput load(unit = "N.m") "Torque against the positive direction, 0 to 0.002"
    annotation(Placement(transformation(extent = {{-374, 186}, {-346, 214}})));
  Modelica.Blocks.Interfaces.RealOutput speed(unit = "rad/s") "Of the propeller"
    annotation(Placement(transformation(extent = {{436, -34}, {464, -6}})));
  Modelica.Blocks.Interfaces.RealOutput current(unit = "A") "Through the motor, as the sensor's filter shows it"
    annotation(Placement(transformation(extent = {{436, -134}, {464, -106}})));
equation
  connect(uno.GND, groundBoard.p) annotation(Line(points = {{-223, 63}, {-223, 70}, {-345, 70}, {-345, -20}}, color = {0, 0, 255}));
  connect(uno.V5, potentiometer.pin_p) annotation(Line(points = {{-192.5, -63}, {-192.5, -100}, {-280, -100}, {-280, -125}, {-268, -125}}, color = {0, 0, 255}));
  connect(potentiometer.pin_n, groundPot.p) annotation(Line(points = {{-248, -125}, {-179, -125}, {-179, -138}}, color = {0, 0, 255}));
  connect(potentiometer.contact, uno.A0) annotation(Line(points = {{-251, -135}, {-250, -135}, {-250, -180}, {-161, -180}, {-161, -63}}, color = {0, 0, 255}));
  connect(angle, perDegree.u) annotation(Line(points = {{-346, -200}, {-310, -200}}, color = {0, 0, 127}));
  connect(perDegree.y, potentiometer.r) annotation(Line(points = {{-289, -200}, {-258, -200}, {-258, -137}}, color = {0, 0, 127}));
  connect(uno.D9, legD9.control) annotation(Line(points = {{-191.5, 63}, {-191.5, 75}, {10, 75}}, color = {0, 0, 255}));
  connect(uno.D10, legD10.control) annotation(Line(points = {{-198, 63}, {-198, 180}, {200, 180}, {200, 75}, {180, 75}}, color = {0, 0, 255}));
  connect(supply.p, legD9.n2) annotation(Line(points = {{85, 150}, {70, 150}, {70, 100}, {20, 100}, {20, 85}}, color = {0, 0, 255}));
  connect(supply.p, legD10.n2) annotation(Line(points = {{85, 150}, {70, 150}, {70, 100}, {170, 100}, {170, 85}}, color = {0, 0, 255}));
  connect(supply.n, groundSupply.p) annotation(Line(points = {{105, 150}, {145, 150}, {145, 135}}, color = {0, 0, 255}));
  connect(legD9.n1, supply.n) annotation(Line(points = {{15, 85}, {15, 170}, {130, 170}, {130, 150}, {105, 150}}, color = {0, 0, 255}));
  connect(legD10.n1, supply.n) annotation(Line(points = {{175, 85}, {175, 90}, {190, 90}, {190, 150}, {105, 150}}, color = {0, 0, 255}));
  connect(legD9.p, currentSensor.p) annotation(Line(points = {{20, 65}, {20, 25}, {40, 25}}, color = {0, 0, 255}));
  connect(currentSensor.n, winding.p) annotation(Line(points = {{60, 25}, {124, 25}}, color = {0, 0, 255}));
  connect(winding.n, motor.p) annotation(Line(points = {{144, 25}, {170, 15}}, color = {0, 0, 255}));
  connect(motor.n, legD10.p) annotation(Line(points = {{170, 35}, {170, 65}}, color = {0, 0, 255}));
  connect(motor.flange, rotor.flange_a) annotation(Line(points = {{180, 25}, {215, 25}}, color = {0, 0, 0}));
  connect(rotor.flange_b, propeller.flange_a) annotation(Line(points = {{235, 25}, {295, 25}}, color = {0, 0, 0}));
  connect(friction.flange_a, rotor.flange_b) annotation(Line(points = {{258, -22}, {235, 25}}, color = {0, 0, 0}));
  connect(friction.flange_b, case_.flange) annotation(Line(points = {{278, -22}, {330, -22}, {330, -70.5}, {345, -70.5}}, color = {0, 0, 0}));
  connect(propeller.flange_b, air.flange) annotation(Line(points = {{315, 25}, {395, 25}}, color = {0, 0, 0}));
  connect(load, against.u) annotation(Line(points = {{-346, 200}, {230, 200}, {230, 75}, {248, 75}}, color = {0, 0, 127}));
  connect(against.y, push.tau) annotation(Line(points = {{271, 75}, {323, 75}}, color = {0, 0, 127}));
  connect(push.flange, propeller.flange_b) annotation(Line(points = {{345, 75}, {370, 75}, {370, 25}, {315, 25}}, color = {0, 0, 0}));
  connect(speedSensor.flange, propeller.flange_b) annotation(Line(points = {{350, -20}, {340, -20}, {340, 25}, {315, 25}}, color = {0, 0, 0}));
  connect(speedSensor.w, speed) annotation(Line(points = {{371, -20}, {436, -20}}, color = {0, 0, 127}));
  connect(currentSensor.i, currentFilter.u) annotation(Line(points = {{50, 14}, {50, -115}, {348, -115}}, color = {0, 0, 127}));
  connect(currentFilter.y, current) annotation(Line(points = {{371, -115}, {436, -115}}, color = {0, 0, 127}));
  connect(currentSensor.i, perAmpere.u) annotation(Line(points = {{50, 14}, {50, -85}, {34, -85}}, color = {0, 0, 127}));
  connect(perAmpere.y, sensorOut.v) annotation(Line(points = {{11, -85}, {-10, -85}, {-10, -120}, {-31, -120}}, color = {0, 0, 127}));
  connect(sensorOut.n, middle.p) annotation(Line(points = {{-43, -130}, {-43, -170}, {0, -170}}, color = {0, 0, 255}));
  connect(middle.n, groundSensor.p) annotation(Line(points = {{20, -170}, {48, -170}, {48, -200}}, color = {0, 0, 255}));
  connect(sensorOut.p, filterR.p) annotation(Line(points = {{-43, -110}, {-43, -96}, {-83, -96}}, color = {0, 0, 255}));
  connect(filterR.n, uno.A1) annotation(Line(points = {{-103, -96}, {-154.5, -96}, {-154.5, -63}}, color = {0, 0, 255}));
  connect(filterC.p, filterR.n) annotation(Line(points = {{-105, -160}, {-130, -160}, {-130, -96}, {-103, -96}}, color = {0, 0, 255}));
  connect(filterC.n, groundFilter.p) annotation(Line(points = {{-85, -160}, {-54, -160}, {-54, -182}}, color = {0, 0, 255}));
  annotation(
    Icon(graphics = {
      Rectangle(extent = {{-90, 20}, {-80, -20}}),
      Rectangle(extent = {{-80, 50}, {0, -50}}),
      Line(points = {{0, 0}, {40, 0}}),
      Ellipse(extent = {{40, 90}, {60, 10}}),
      Ellipse(extent = {{40, 10}, {60, -10}}, fillPattern = FillPattern.Solid),
      Ellipse(extent = {{40, -10}, {60, -90}})}),
    Diagram(coordinateSystem(extent = {{-310, -240}, {390, 220}})),
    experiment(StopTime = 4, Interval = 0.01),
    Documentation(info = "<html><p>A potentiometer on A0 asks a current, a current sensor on A1 reads it (2.5 V is none, 0 and 5 V are -0.5 and +0.5 A), D9 and D10 turn an H-bridge; with both low the motor brakes. Motor: Faulhaber 2224 U 012 SR, 12 V. Propeller: APC Slow Flyer 8x3.8. The winding's 203 uH changes no speed or current here, so it is left out.</p></html>"));
end MotorRig;
