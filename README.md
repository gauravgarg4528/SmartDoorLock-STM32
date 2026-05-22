# Smart Door Lock System — STM32F446RE + FreeRTOS

## Project Overview
A real-time smart door lock system implemented on STM32F446RE 
using FreeRTOS. The system uses multiple RTOS concepts to manage 
door access control with LED indicators and buzzer alerts.

## RTOS Concepts Used
| Concept | Implementation |
|---|---|
| Task Management | 3 concurrent tasks running simultaneously |
| Priority Scheduling | High/Normal/Low priority tasks |
| Event Flags | Button press detection and auto-lock trigger |
| Mutex | Shared door state protection |
| Software Timer | 5-second auto-lock feature |

## Hardware Requirements
| Component | Pin | Quantity |
|---|---|---|
| STM32F446RE Nucleo | - | 1 |
| Green LED | PA5 | 1 |
| Red LED | PC0 | 1 |
| Yellow LED | PC1 | 1 |
| Buzzer | PC2 | 1 |
| Push Button | PC3 | 1 |
| Push Button | PC4 | 1 |
| 220Ω Resistor | - | 3 |
| Breadboard + Wires | - | 1 |

## How It Works
- BUTTON 1 (PC3) = Correct Password → Green LED ON → Auto lock in 5 sec
- BUTTON 2 (PC4) = Wrong Attempt → Red LED + Buzzer
- 3 Wrong Attempts = LOCKDOWN → Rapid alarm
- Auto Lock = Yellow LED ON after 5 seconds

## Task Architecture
- SecurityTask (HIGH) → Reads buttons, fires event flags
- DoorControlTask (NORMAL) → Controls LEDs, buzzer, timer
- DisplayTask (LOW) → Prints status every 3 seconds

## Course
RTOS Development | 24ECE4204 | Chitkara University Punjab
