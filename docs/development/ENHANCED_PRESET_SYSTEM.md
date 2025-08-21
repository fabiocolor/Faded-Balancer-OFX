# Enhanced Preset System Implementation Guide

**Status:** 🚧 Implementation Plan - Major Enhancement  
**Target Version:** v1.5.0  
**Created:** August 21, 2025

## Overview

This document outlines the implementation of an enhanced preset system that overcomes the main limitation of the DCTL version: **presets can now modify UI sliders directly** and users can create, save, and manage custom presets locally.

## Key Improvements Over Current System

### ❌ **Current v1.4.0 Limitations**
- Presets are non-destructive (don't modify UI sliders)
- No way to see what parameters a preset uses
- Cannot save custom presets
- Limited to 10 factory presets

### ✅ **Enhanced v1.5.0 Capabilities**
- **Dynamic UI Updates**: Presets modify actual slider values
- **Parameter Visibility**: Users see exactly what values presets use
- **Custom Preset Creation**: Save modified presets with custom names
- **Preset State Tracking**: Automatic "Custom" label when presets are modified
- **Local Storage**: User presets persist between sessions
- **Preset Management**: Load, save, rename, delete custom presets

## Architecture Design

### 1. Preset Parameter Structure

```cpp
// Enhanced preset parameter set (59 base + preset management)
struct PresetData {
    std::string name;
    std::string description;
    bool isFactory;  // true for built-in presets
    
    // All 57 processing parameters (excluding preset selector and test gain)
    double fadeCorrection;
    double globalOffset;
    double globalShadows;
    double globalMidtones;
    double globalHighlights;
    bool preserveLuminance;
    
    // Per-channel parameters (12 total)
    double redOffset, redShadows, redMidtones, redHighlights;
    double greenOffset, greenShadows, greenMidtones, greenHighlights;
    double blueOffset, blueShadows, blueMidtones, blueHighlights;
    
    // Channel mixing parameters (6 total)
    int redDarkenWith, redLightenWith;
    int greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;
    
    // Channel operations (4 total)
    int replaceRed, replaceGreen, replaceBlue;
    int channelRemoval;
    
    // Output controls
    bool outputToCineonLog;
};
```

### 2. Enhanced Parameter Set (65 Total)

#### **Preset Management Controls (+6 new parameters)**
- 🎯 **Preset Selector** - Dropdown: Factory presets + Custom presets + "Custom" state
- 💾 **Save Preset** - Button: Save current settings as custom preset
- 📝 **Preset Name** - String field: Name for new custom preset
- 🗑️ **Delete Preset** - Button: Remove selected custom preset
- 📂 **Import Preset** - Button: Load preset from file
- 📤 **Export Preset** - Button: Save preset to file

#### **All Existing Parameters (59 total)**
- All current v1.4.0 parameters remain unchanged
- Presets now modify these parameters directly instead of internal processing values

### 3. Preset State Management

```cpp
enum PresetState {
    FACTORY_PRESET,    // Unmodified factory preset
    CUSTOM_PRESET,     // Loaded custom preset
    MODIFIED_PRESET,   // Factory/custom preset that has been modified
    NO_PRESET         // No preset selected (manual parameters)
};

class PresetManager {
public:
    // Core functionality
    void applyPreset(const std::string& presetName);
    void saveCustomPreset(const std::string& name, const std::string& description);
    void deleteCustomPreset(const std::string& name);
    PresetState getCurrentState();
    
    // Parameter change detection
    void trackParameterChange(const std::string& paramName);
    bool hasPresetBeenModified();
    
    // File operations
    void exportPreset(const std::string& filePath, const PresetData& preset);
    PresetData importPreset(const std::string& filePath);
    
    // Storage management
    void loadUserPresets();
    void saveUserPresets();
};
```

### 4. User Interface Changes

#### **Enhanced Preset Selector**
```
🎯 Preset Selector: [Dropdown Menu]
├── Factory Presets:
│   ├── None (Default)
│   ├── Red Compress Mid
│   ├── Balanced Aggregate
│   ├── [... 8 more factory presets]
├── ──────────────────
├── Custom Presets:
│   ├── My Kodachrome Fix
│   ├── Sunset Restoration
│   ├── [... user presets]
├── ──────────────────
└── ** Custom ** (appears when factory/custom preset is modified)
```

#### **Preset Management UI Section**
```
┌─ Preset Management ─────────────────────────────┐
│ 💾 Save Preset    📝 Name: [_______________]    │
│ 🗑️ Delete Preset  📂 Import  📤 Export         │
└─────────────────────────────────────────────────┘
```

### 5. File Storage System

#### **Storage Locations**
```
macOS:    ~/Library/Preferences/FadedBalancerPro/presets/
Windows:  %APPDATA%/FadedBalancerPro/presets/
Linux:    ~/.config/FadedBalancerPro/presets/
```

#### **File Format (JSON)**
```json
{
  "version": "1.5.0",
  "preset": {
    "name": "Custom Kodachrome Fix",
    "description": "Restored Kodachrome with enhanced reds",
    "created": "2025-08-21T10:30:00Z",
    "isFactory": false,
    "parameters": {
      "fadeCorrection": 0.65,
      "globalOffset": 0.02,
      "globalShadows": -0.15,
      "globalMidtones": 1.2,
      "globalHighlights": 1.1,
      "preserveLuminance": true,
      "redOffset": 0.05,
      "redShadows": -0.1,
      "redMidtones": 0.8,
      "redHighlights": 1.05,
      // ... all other parameters
    }
  }
}
```

## Implementation Workflow

### Phase 1: Core Preset Engine
1. **Extend Parameter System**
   - Add preset management parameters to OFX plugin
   - Implement PresetManager class
   - Add parameter change tracking

2. **Factory Preset Integration**
   - Convert current non-destructive presets to parameter modification system
   - Implement preset application that updates UI sliders
   - Add preset state detection

### Phase 2: Custom Preset System
1. **Storage Implementation**
   - JSON serialization/deserialization
   - Cross-platform file system integration
   - User directory management

2. **UI Integration**
   - Enhanced preset selector with custom presets
   - Preset management controls
   - Real-time state updates

### Phase 3: Advanced Features
1. **Import/Export Functionality**
   - File dialog integration for preset sharing
   - Preset validation and error handling
   - Batch preset operations

2. **User Experience Enhancements**
   - Preset descriptions and tooltips
   - Preset categories/tagging
   - Quick preset comparison

## Technical Implementation Details

### 1. Parameter Change Detection
```cpp
// Track when any parameter changes to detect preset modifications
void FadedBalancerPlugin::parameterChanged(const std::string& paramName) {
    if (m_presetManager.isTrackingChanges() && 
        paramName != kParamPresetSelector) {
        m_presetManager.trackParameterChange(paramName);
        
        if (m_presetManager.hasPresetBeenModified()) {
            // Update preset selector to show "Custom"
            updatePresetSelector("** Custom **");
        }
    }
}
```

### 2. Dynamic Preset Application
```cpp
void PresetManager::applyPreset(const std::string& presetName) {
    PresetData preset = getPreset(presetName);
    
    // Temporarily disable change tracking to avoid "Custom" state
    m_trackingChanges = false;
    
    // Apply all parameter values to UI sliders
    m_plugin->setParameterValue("fadeCorrection", preset.fadeCorrection);
    m_plugin->setParameterValue("globalOffset", preset.globalOffset);
    // ... apply all parameters
    
    // Re-enable tracking and set current state
    m_trackingChanges = true;
    m_currentState = FACTORY_PRESET;
    m_currentPresetName = presetName;
}
```

### 3. Custom Preset Saving
```cpp
void PresetManager::saveCustomPreset(const std::string& name, 
                                   const std::string& description) {
    PresetData preset;
    preset.name = name;
    preset.description = description;
    preset.isFactory = false;
    
    // Capture all current parameter values
    preset.fadeCorrection = m_plugin->getParameterValue("fadeCorrection");
    preset.globalOffset = m_plugin->getParameterValue("globalOffset");
    // ... capture all parameters
    
    // Save to user presets and update UI
    m_userPresets[name] = preset;
    saveUserPresets();
    updatePresetSelector();
}
```

## User Workflow Examples

### Example 1: Modifying Factory Preset
1. User selects "Red Compress Mid" preset
2. UI sliders update to show preset values
3. User adjusts "Red Midtones" from 0.8 to 0.65
4. Preset selector automatically changes to "** Custom **"
5. User clicks "Save Preset", names it "My Red Fix"
6. New preset appears in Custom Presets section

### Example 2: Sharing Presets
1. User creates custom preset "Sunset Film Restoration"
2. User clicks "Export Preset", saves to Desktop as "sunset_restoration.fbp"
3. User shares file with colleague
4. Colleague clicks "Import Preset", loads the file
5. "Sunset Film Restoration" appears in their Custom Presets

### Example 3: Preset Comparison
1. User loads "Balanced Aggregate" preset
2. User sees exact parameter values used by preset
3. User can manually recreate or modify the preset
4. User understands the correction strategy used

## Benefits Over Current System

### ✅ **For Users**
- **Transparency**: See exactly what parameters presets use
- **Flexibility**: Modify presets and save variations
- **Workflow**: Build personal preset library
- **Sharing**: Exchange presets with other users
- **Learning**: Understand correction strategies

### ✅ **For Developers**  
- **Extensibility**: Easy to add new factory presets
- **Maintainability**: Presets as data, not hardcoded
- **User Feedback**: Users can share successful presets
- **Customization**: Each user can optimize for their material

## Implementation Challenges & Solutions

### Challenge 1: UI Responsiveness
**Problem**: Applying presets with 57 parameters might cause UI lag
**Solution**: Batch parameter updates and optimize change notifications

### Challenge 2: Cross-Platform Storage
**Problem**: Different OS preferences directories and permissions
**Solution**: Unified storage abstraction with fallback locations

### Challenge 3: Preset Versioning  
**Problem**: Presets created in v1.5.0 might not work in future versions
**Solution**: Version tracking in preset files with migration support

### Challenge 4: Parameter Validation
**Problem**: Imported presets might have invalid parameter ranges
**Solution**: Validation and clamping during preset load

## Migration from v1.4.0

### Automatic Migration
- Current factory presets converted to new parameter-modification system
- Existing user workflows unchanged (presets still work)
- No breaking changes to current parameter structure

### Enhanced Capabilities
- Users can now see what the factory presets actually do
- Factory presets become starting points for custom variations
- Full transparency in preset behavior

## Testing Strategy

### 1. Functional Testing
- Preset application updates all UI sliders correctly
- Parameter changes trigger "Custom" state
- Save/load custom presets preserve all values
- Import/export maintains preset integrity

### 2. Performance Testing
- Preset application is instantaneous
- Large custom preset libraries don't slow UI
- File I/O operations don't block processing

### 3. Cross-Platform Testing
- Preset storage works on macOS, Windows, Linux
- File paths and permissions handled correctly
- UI elements render properly on all platforms

## Future Enhancements (v1.6.0+)

### Advanced Features
- **Preset Categories**: Organize presets by film type, decade, etc.
- **Preset Interpolation**: Blend between two presets
- **Batch Processing**: Apply presets to multiple clips
- **Preset Analytics**: Track most-used presets and parameters
- **Cloud Sync**: Share presets across devices (optional)

### Professional Features
- **Preset Validation**: Verify presets work with specific footage
- **A/B Comparison**: Quick switching between presets
- **Preset History**: Undo/redo for preset changes
- **Smart Suggestions**: AI-suggested presets based on footage analysis

## Conclusion

The enhanced preset system transforms FadedBalancer Pro from a tool with static factory presets to a fully customizable restoration platform. Users gain complete transparency into preset behavior, can create their own presets, and build personal libraries of corrections.

This addresses the main limitation of the DCTL version while maintaining the professional workflow and real-time performance that makes the plugin production-ready.

**Implementation Priority:** High - This feature significantly enhances user workflow and addresses a key limitation of the current system.

---
*Last Updated: August 21, 2025*
