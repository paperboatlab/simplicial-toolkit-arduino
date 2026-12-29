// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
model MotorRig "A geared motor with an encoder on an Uno"
  model Motor "A DC motor with its gear, seen at the gear's shaft"
    parameter Modelica.Units.SI.Resistance R "Of the winding";
    parameter Modelica.Units.SI.ElectricalTorqueConstant k "N.m for each A, and V for each rad/s";
    parameter Modelica.Units.SI.RotationalDampingConstant d "Friction of the motor and the gear";
    parameter Modelica.Units.SI.Inertia J "Of the rotor and the gear, at the shaft";
    Modelica.Electrical.Analog.Interfaces.PositivePin p
      annotation(Placement(transformation(extent = {{-10, 90}, {10, 110}})));
    Modelica.Electrical.Analog.Interfaces.NegativePin n
      annotation(Placement(transformation(extent = {{-10, -110}, {10, -90}})));
    Modelica.Mechanics.Rotational.Interfaces.Flange_b flange "The gear's shaft"
      annotation(Placement(transformation(extent = {{90, -10}, {110, 10}})));
  protected
    Modelica.Electrical.Analog.Basic.Resistor winding(R = R)
      annotation(Placement(transformation(origin = {0, 60}, extent = {{-10, -10}, {10, 10}}, rotation = -90)));
    Modelica.Electrical.Analog.Basic.RotationalEMF emf(k = k)
      annotation(Placement(transformation(extent = {{-10, -10}, {10, 10}})));
    Modelica.Mechanics.Rotational.Components.Inertia rotor(J = J)
      annotation(Placement(transformation(extent = {{30, -10}, {50, 10}})));
    Modelica.Mechanics.Rotational.Components.Damper friction(d = d)
      annotation(Placement(transformation(origin = {66, -30}, extent = {{-10, -10}, {10, 10}}, rotation = -90)));
    Modelica.Mechanics.Rotational.Components.Fixed housing
      annotation(Placement(transformation(origin = {66, -60}, extent = {{-10, -10}, {10, 10}})));
  equation
    connect(p, winding.p);
    connect(winding.n, emf.p);
    connect(emf.n, n);
    connect(emf.flange, rotor.flange_a);
    connect(rotor.flange_b, flange);
    connect(friction.flange_a, flange);
    connect(friction.flange_b, housing.flange);
    annotation(Icon(graphics = {
      Rectangle(extent = {{56, -10}, {92, 10}}, lineColor = {64, 64, 64}, fillColor = {192, 192, 192}, fillPattern = FillPattern.Solid),
      Line(points = {{0, 90}, {0, 60}}, color = {0, 0, 255}),
      Line(points = {{0, -90}, {0, -60}}, color = {0, 0, 255}),
      Ellipse(extent = {{-60, -60}, {60, 60}}, lineColor = {64, 64, 64}, fillColor = {215, 215, 215}, fillPattern = FillPattern.Solid),
      Text(extent = {{-40, -34}, {40, 34}}, textString = "M"),
      Text(extent = {{-100, 140}, {100, 105}}, textString = "%name")}));
  end Motor;

  PaperboatBoards.toolkit_for_arduino.uno_r3 uno
    annotation(Placement(transformation(origin = {-90, -10}, extent = {{-10, -10}, {10, 10}})));
  PaperboatBoards.Parts.Driver driver(supply = 12)
    annotation(Placement(transformation(origin = {80, 40}, extent = {{-10, -10}, {10, 10}})));
  // Pololu's 12 V gearmotor #4884, 34:1
  Motor motor(R = 20.8, k = 0.60, d = 2.0e-3, J = 6e-4)
    annotation(Placement(transformation(origin = {150, 40}, extent = {{-10, -10}, {10, 10}})));
  Modelica.Mechanics.Rotational.Components.Inertia load(J = 5e-4)
    annotation(Placement(transformation(origin = {200, 40}, extent = {{-10, -10}, {10, 10}})));
  PaperboatBoards.Parts.Encoder encoder(a = "D2", b = "D3")
    annotation(Placement(transformation(origin = {250, 40}, extent = {{-10, -10}, {10, 10}})));
  Modelica.Electrical.Analog.Basic.Ground ground
    annotation(Placement(transformation(origin = {120, -30}, extent = {{-10, -10}, {10, 10}})));
equation
  connect(uno.D9, driver.in1);
  connect(uno.GND, driver.GND);
  connect(driver.out1, motor.p);
  connect(motor.n, driver.GND);
  connect(driver.GND, ground.p);
  connect(motor.flange, load.flange_a);
  connect(load.flange_b, encoder.flange);
  annotation(
    experiment(StopTime = 2, Interval = 0.01),
    Documentation(info = "<html>
<p>Pin D9 of the Uno drives a motor through a motor driver on 12 V. An encoder on the shaft is on pins D2 and D3.
Give D9 a value from 0 to 1 and the motor turns: at 1 it reaches 18 rad/s. Export the model as a station to try a
controller on it before it meets the real motor.</p>
<p>The motor is Pololu's <a href=\"https://www.pololu.com/product/4884\">12 V gearmotor #4884</a> (34:1, with a
48 CPR encoder, which is 408 pulses for each turn of the shaft). Its numbers give the data sheet's speed against
torque: the current then reads about a third below the sheet's. The two inertias are assumed.</p>
</html>"));
end MotorRig;
