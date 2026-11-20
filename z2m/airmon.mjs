// Zigbee2MQTT external converter for the AirMon SEN66 monitor.
//
// Temperature, humidity, CO2 and PM2.5 use standard clusters. PM1.0, PM10 and
// the VOC / NOx indices have no standard cluster and are sent as Analog Input
// (genAnalogInput) on their own endpoints; this converter names them.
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

const fzAnalogInputs = {
    cluster: "genAnalogInput",
    type: ["attributeReport", "readResponse"],
    convert: (model, msg, publish, options, meta) => {
        const input = analogInputs[msg.endpoint.ID];
        const value = msg.data.presentValue;
        if (input === undefined || typeof value !== "number") return;
        const factor = 10 ** input.precision;
        return {[input.name]: Math.round(value * factor) / factor};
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

const reporting = {min: 10, max: 300};

export default {
    zigbeeModel: ["AirMon-SEN66"],
    model: "AirMon-SEN66",
    vendor: "AirMon",
    description: "DIY air quality monitor (M5Stack NanoC6 + Sensirion SEN66)",
    extend: [
        m.temperature({reporting: {...reporting, change: 20}}),
        m.humidity({reporting: {...reporting, change: 100}}),
        m.co2({reporting: {...reporting, change: 0.000025}}),
        m.pm25({reporting: {...reporting, change: 1}}),
        analogInputsExtend,
    ],
};
