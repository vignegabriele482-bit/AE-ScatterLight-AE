(function () {
    var found = false;
    for (var i = 0; i < app.effects.length; i++) {
        if (app.effects[i].matchName === "GiftFX ScatterLight") { found = true; break; }
    }
    if (!found) { throw new Error("散射光插件尚未加载。请安装 ScatterLight.aex 并重启 After Effects。"); }
    if (!app.project) { app.newProject(); }
    var folder = app.project.items.addFolder("散射光示例 Scatter Light");
    var names = ["Scatter Light_01_白色散射", "Scatter Light_02_彩色星芒", "Scatter Light_03_旋涡散射"];
    var result = [];
    var main = null;
    for (var j = 0; j < 3; j++) {
        var comp = app.project.items.addComp(names[j], 1254, 1254, 1, 3, 24);
        comp.parentFolder = folder;
        comp.workAreaStart = 0;
        comp.workAreaDuration = 3;
        var layer = comp.layers.addSolid([0, 0, 0], "Scatter Light", 1254, 1254, 1, 3);
        var fx = layer.property("ADBE Effect Parade").addProperty("GiftFX ScatterLight");
        fx.name = "散射光";
        fx.property(1).setValue(j + 1);
        fx.property(13).setValue(j === 0 ? 0 : 35);
        if (j === 2) { fx.property(11).setValue(1.1); }
        // Effect Opacity is a native animatable parameter: avoid hard cuts in example use.
        fx.property(16).setValueAtTime(0, 0);
        fx.property(16).setValueAtTime(0.25, 100);
        fx.property(16).setValueAtTime(2.5, 100);
        fx.property(16).setValueAtTime(3, 0);
        for (var k = 1; k <= 4; k++) {
            fx.property(16).setTemporalEaseAtKey(k, [new KeyframeEase(0, 33.333)], [new KeyframeEase(0, 33.333)]);
            fx.property(16).setInterpolationTypeAtKey(k, KeyframeInterpolationType.BEZIER, KeyframeInterpolationType.BEZIER);
        }
        comp.time = 1;
        if (j === 0) { main = comp; }
        result.push('{"id":' + comp.id + ',"name":"' + names[j] + '"}');
    }
    main.openInViewer();
    return '[' + result.join(',') + ']';
}());
