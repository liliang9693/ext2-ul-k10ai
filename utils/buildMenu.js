import { formatMessage } from './translation';
/**
 * 从数组构建menu选项
 * @param {*} source 
 * @param {*} defaultValue  默认值
 * @returns 
 */
export const buildMenuFromArray = (source, defaultValue) => {
  const options = []
  if (Array.isArray(source)) {
    for (let i = 0; i < source.length; i++) {
      const item = source[i]
      const option = {}
      option.value = item[1]
      option.text = item[0]
      if (typeof item[0] === 'object') {
        option.text = formatMessage(item[0])
      }
      options.push(option)
    }
  }
  if (defaultValue) {
    const index = options.findIndex(option => option.value === defaultValue)
    if (index >= 0) {
      options.unshift(options.splice(index, 1)[0])
    }
  }
  return options
}

export const buildLabelMenuFromArray = (source, defaultValue) => {
  const options = []
  if (Array.isArray(source)) {
    for (let i = 0; i < source.length; i++) {
      const item = source[i]
      const option = {}
      option.value = item[1]
      option.label = item[0]
      if (typeof item[0] === 'object') {
        option.text = formatMessage(item[0])
      }
      options.push(option)
    }
  }
  if (defaultValue) {
    const index = options.findIndex(option => option.value === defaultValue)
    if (index >= 0) {
      options.unshift(options.splice(index, 1)[0])
    }
  }
  return options
}


/**
 * 从对象构建menu选项
 * @param {*} object 
 * @param {*} defaultValue 默认值 
 * @param {*} useKey 是否使用对象的 key作为 menu 选项
 * @returns 
 */
export const buildMenuFromObj=(object, defaultValue, useKey)=>{
  const options = []
  for (const key in object) {
    if (Object.hasOwnProperty.call(object, key)) {
      const element = object[key];
      const option = {}
      if (useKey) {
        option.text = key
        option.value = key
      } else {
        option.text = element
        option.value = element
      }
      options.push(option)
    }
  }
  if (defaultValue) {
    const index = options.findIndex(option => option.value === defaultValue)
    if (index >= 0) {
      options.unshift(options.splice(index, 1)[0])
    }
  }
  return options;
}

export const buildLabelMenuFromObj=(object, defaultValue, useKey)=>{
  const options = []
  for (const key in object) {
    if (Object.hasOwnProperty.call(object, key)) {
      const element = object[key];
      const option = {}
      if (useKey) {
        option.label = key
        option.value = key
      } else {
        option.label = element
        option.value = element
      }
      options.push(option)
    }
  }
  if (defaultValue) {
    const index = options.findIndex(option => option.value === defaultValue)
    if (index >= 0) {
      options.unshift(options.splice(index, 1)[0])
    }
  }
  return options;
}