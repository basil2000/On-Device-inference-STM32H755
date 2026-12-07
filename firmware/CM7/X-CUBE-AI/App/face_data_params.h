/**
  ******************************************************************************
  * @file    face_data_params.h
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-12-07T18:19:22-0500
  * @brief   AI Tool Automatic Code Generator for Embedded NN computing
  ******************************************************************************
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  ******************************************************************************
  */

#ifndef FACE_DATA_PARAMS_H
#define FACE_DATA_PARAMS_H

#include "ai_platform.h"

/*
#define AI_FACE_DATA_WEIGHTS_PARAMS \
  (AI_HANDLE_PTR(&ai_face_data_weights_params[1]))
*/

#define AI_FACE_DATA_CONFIG               (NULL)


#define AI_FACE_DATA_ACTIVATIONS_SIZES \
  { 9932, }
#define AI_FACE_DATA_ACTIVATIONS_SIZE     (9932)
#define AI_FACE_DATA_ACTIVATIONS_COUNT    (1)
#define AI_FACE_DATA_ACTIVATION_1_SIZE    (9932)



#define AI_FACE_DATA_WEIGHTS_SIZES \
  { 4036, }
#define AI_FACE_DATA_WEIGHTS_SIZE         (4036)
#define AI_FACE_DATA_WEIGHTS_COUNT        (1)
#define AI_FACE_DATA_WEIGHT_1_SIZE        (4036)



#define AI_FACE_DATA_ACTIVATIONS_TABLE_GET() \
  (&g_face_activations_table[1])

extern ai_handle g_face_activations_table[1 + 2];



#define AI_FACE_DATA_WEIGHTS_TABLE_GET() \
  (&g_face_weights_table[1])

extern ai_handle g_face_weights_table[1 + 2];


#endif    /* FACE_DATA_PARAMS_H */
