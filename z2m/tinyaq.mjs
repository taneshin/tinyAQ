// Zigbee2MQTT external converter for the tinyAQ SEN66 monitor.
//
// Temperature, humidity, CO2 and PM2.5 use standard clusters. PM1.0, PM10 and
// the VOC / NOx indices have no standard cluster and are sent as Analog Input
// (genAnalogInput) on their own endpoints; this converter names them.
// "Readings suspect" is a Binary Input (genBinaryInput) on endpoint 17.
//
// While the sensor has no valid value (warm-up, a fault flag, a sensor
// failure) the device reports the ZCL "invalid" value: 0x8000 for temperature,
// 0xFFFF for humidity, NaN for the others. This converter publishes those as
// null, which Home Assistant shows as unknown, instead of -327.68 °C or a
// frozen last value.
//
// Install: copy this file to <z2m data>/external_converters/ and restart
// Zigbee2MQTT (2.x). Endpoint numbers must match src/config.h.

import * as exposes from "zigbee-herdsman-converters/lib/exposes";
import * as m from "zigbee-herdsman-converters/lib/modernExtend";

const e = exposes.presets;
const ea = exposes.access;

const analogInputs = {
    13: {name: "pm1", unit: "µg/m³", description: "Measured PM1.0 (particulate matter) concentration", precision: 1},
    14: {name: "pm10", unit: "µg/m³", description: "Measured PM10 (particulate matter) concentration", precision: 1},
    15: {name: "voc_index", unit: undefined, description: "Sensirion VOC index (100 = 24 h average)", precision: 0},
    16: {name: "nox_index", unit: undefined, description: "Sensirion NOx index (1 = 24 h average)", precision: 0},
};
const suspectEndpoint = 17;

const round = (value, precision) => {
    const factor = 10 ** precision;
    return Math.round(value * factor) / factor;
};

// fromZigbee for a standard measured value: `invalid` (or NaN) becomes null.
const measured = (name, invalid, scale, precision) => (model, msg, publish, options, meta) => {
    const value = msg.data.measuredValue;
    if (typeof value !== "number") return;
    if (Number.isNaN(value) || value === invalid) return {[name]: null};
    return {[name]: round(value / scale, precision)};
};

const fzAnalogInputs = {
    cluster: "genAnalogInput",
    type: ["attributeReport", "readResponse"],
    convert: (model, msg, publish, options, meta) => {
        const input = analogInputs[msg.endpoint.ID];
        const value = msg.data.presentValue;
        if (input === undefined || typeof value !== "number") return;
        return {[input.name]: Number.isNaN(value) ? null : round(value, input.precision)};
    },
};

const fzSuspect = {
    cluster: "genBinaryInput",
    type: ["attributeReport", "readResponse"],
    convert: (model, msg, publish, options, meta) => {
        const value = msg.data.presentValue;
        if (msg.endpoint.ID !== suspectEndpoint || value === undefined) return;
        return {readings_suspect: value === 1 || value === true};
    },
};

const analogInputsExtend = {
    isModernExtend: true,
    fromZigbee: [fzAnalogInputs],
    exposes: Object.values(analogInputs).map((input) => {
        let expose = e.numeric(input.name, ea.STATE_GET).withDescription(input.description);
        if (input.unit) expose = expose.withUnit(input.unit);
        return expose;
    }),
    toZigbee: [
        {
            key: Object.values(analogInputs).map((input) => input.name),
            convertGet: async (entity, key, meta) => {
                const id = Object.keys(analogInputs).find((ep) => analogInputs[ep].name === key);
                await meta.device.getEndpoint(Number(id)).read("genAnalogInput", ["presentValue"]);
            },
        },
    ],
    configure: [
        async (device, coordinatorEndpoint) => {
            for (const id of Object.keys(analogInputs)) {
                const endpoint = device.getEndpoint(Number(id));
                await endpoint.bind("genAnalogInput", coordinatorEndpoint);
                await endpoint.configureReporting("genAnalogInput", [
                    {attribute: "presentValue", minimumReportInterval: 10, maximumReportInterval: 300, reportableChange: 1},
                ]);
                await endpoint.read("genAnalogInput", ["presentValue"]);
            }
        },
    ],
};

const suspectExtend = {
    isModernExtend: true,
    fromZigbee: [fzSuspect],
    exposes: [
        e
            .binary("readings_suspect", ea.STATE_GET, true, false)
            .withDescription("A sensor fault, a power/fan warning or condensing humidity (95+ %RH): readings may be wrong"),
    ],
    toZigbee: [
        {
            key: ["readings_suspect"],
            convertGet: async (entity, key, meta) => {
                await meta.device.getEndpoint(suspectEndpoint).read("genBinaryInput", ["presentValue"]);
            },
        },
    ],
    configure: [
        async (device, coordinatorEndpoint) => {
            const endpoint = device.getEndpoint(suspectEndpoint);
            await endpoint.bind("genBinaryInput", coordinatorEndpoint);
            await endpoint.configureReporting("genBinaryInput", [
                {attribute: "presentValue", minimumReportInterval: 0, maximumReportInterval: 300, reportableChange: 0},
            ]);
            await endpoint.read("genBinaryInput", ["presentValue"]);
        },
    ],
};

const reporting = {min: 10, max: 300};

export default {
    zigbeeModel: ["tinyAQ-SEN66"],
    model: "tinyAQ-SEN66",
    vendor: "tinyAQ",
    description: "DIY air quality monitor (M5Stack NanoC6 + Sensirion SEN66)",
    extend: [
        m.temperature({reporting: {...reporting, change: 20}, fzConvert: measured("temperature", -0x8000, 100, 2)}),
        m.humidity({reporting: {...reporting, change: 100}, fzConvert: measured("humidity", 0xffff, 100, 2)}),
        m.co2({reporting: {...reporting, change: 0.000025}, fzConvert: measured("co2", undefined, 0.000001, 0)}),
        m.pm25({reporting: {...reporting, change: 1}, fzConvert: measured("pm25", undefined, 1, 1)}),
        analogInputsExtend,
        suspectExtend,
    ],
};
