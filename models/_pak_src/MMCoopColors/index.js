"use strict";
var __decorate = (this && this.__decorate) || function (decorators, target, key, desc) {
    var c = arguments.length, r = c < 3 ? target : desc === null ? desc = Object.getOwnPropertyDescriptor(target, key) : desc, d;
    if (typeof Reflect === "object" && typeof Reflect.decorate === "function") r = Reflect.decorate(decorators, target, key, desc);
    else for (var i = decorators.length - 1; i >= 0; i--) if (d = decorators[i]) r = (c < 3 ? d(r) : c > 3 ? d(target, key, r) : d(target, key)) || r;
    return c > 3 && r && Object.defineProperty(target, key, r), r;
};
Object.defineProperty(exports, "__esModule", { value: true });
const path = require("path");
const fs = require("fs");
const EventHandler_1 = require("modloader64_api/EventHandler");
const PluginLifecycle_1 = require("modloader64_api/PluginLifecycle");

const COLORS = ["Green", "Red", "Blue", "Purple"];
const APPLY_CHILD = "MMOnline:ApplyCustomModelChild";

class MMCoopColors {
    preinit() {
        for (const color of COLORS) {
            const file = path.join(__dirname, color, "model.zobj");
            if (fs.existsSync(file)) {
                EventHandler_1.bus.emit(APPLY_CHILD, file);
            }
        }
    }
}
__decorate([
    PluginLifecycle_1.Preinit()
], MMCoopColors.prototype, "preinit", null);
module.exports = MMCoopColors;
